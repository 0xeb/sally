// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixVolumes.h"
#include "PosixPath.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <pwd.h>
#include <set>
#include <sstream>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/mount.h>
#endif

namespace
{
const std::set<std::string> kPseudo = {
    "autofs", "binfmt_misc", "bpf", "cgroup", "cgroup2", "configfs", "debugfs", "devfs", "devpts", "devtmpfs",
    "efivarfs", "fusectl", "hugetlbfs", "mqueue", "nfsd", "nsfs", "overlay", "proc", "pstore", "rpc_pipefs",
    "securityfs", "selinuxfs", "squashfs", "sysfs", "tracefs", "fuse.portal", "fuse.gvfsd-fuse",
    "fuse.snapfuse", "fuse.lxcfs", "fuse.xdg-document-portal"};
const std::set<std::string> kNetwork = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "ncpfs", "9p", "davfs", "afs",
                                        "ceph", "glusterfs", "fuse.sshfs", "fuse.rclone", "fuse.s3fs",
                                        "fuse.glusterfs"};
const std::set<std::string> kOptical = {"iso9660", "udf"};
const std::set<std::string> kCaseInsensitive = {"vfat", "msdos", "exfat", "ntfs", "ntfs3", "fuseblk", "hfsplus"};

bool Under(const std::string& path, const std::string& place)
{
    return path == place || (path.size() > place.size() && path.compare(0, place.size(), place) == 0 &&
                             path[place.size()] == '/');
}

bool RamDisk(const std::string& type)
{
    return type == "tmpfs" || type == "ramfs";
}

bool TemporaryPlace(const std::string& path)
{
    return Under(path, "/tmp") || Under(path, "/var/tmp");
}

bool SystemPlace(const std::string& path)
{
    if (Under(path, "/run/media"))
        return false;
    for (const char* place : {"/proc", "/sys", "/dev", "/run", "/boot", "/snap", "/etc", "/usr", "/var/lib", "/var/snap"})
        if (Under(path, place))
            return true;
    return false;
}

std::string Unescape(const std::string& field)
{
    std::string out;
    for (size_t i = 0; i < field.size(); i++)
    {
        auto octal = [&](size_t k) { return field[k] >= '0' && field[k] <= '7'; };
        if (field[i] == '\\' && i + 3 < field.size() && octal(i + 1) && octal(i + 2) && octal(i + 3))
        {
            out += char((field[i + 1] - '0') * 64 + (field[i + 2] - '0') * 8 + (field[i + 3] - '0'));
            i += 3;
        }
        else
            out += field[i];
    }
    return out;
}

struct Mount
{
    unsigned major = 0, minor = 0;
    std::string root, point, options, type, source, superOptions;
};

bool ParseLine(const std::string& line, Mount& m)
{
    std::istringstream in(line);
    std::vector<std::string> f;
    for (std::string word; in >> word;)
        f.push_back(word);
    const auto dash = std::find(f.begin(), f.end(), "-");
    if (f.size() < 6 || dash == f.end() || dash + 1 == f.end() || dash - f.begin() < 6)
        return false;
    const size_t colon = f[2].find(':');
    if (colon == std::string::npos)
        return false;
    m.major = unsigned(std::strtoul(f[2].c_str(), nullptr, 10));
    m.minor = unsigned(std::strtoul(f[2].c_str() + colon + 1, nullptr, 10));
    m.root = Unescape(f[3]);
    m.point = Unescape(f[4]);
    m.options = f[5];
    m.type = *(dash + 1);
    m.source = f.end() - dash > 2 ? Unescape(*(dash + 2)) : std::string();
    m.superOptions = f.end() - dash > 3 ? Unescape(*(dash + 3)) : std::string();
    return true;
}

bool HasOption(const std::string& options, const char* option)
{
    std::istringstream in(options);
    for (std::string o; std::getline(in, o, ',');)
        if (o == option)
            return true;
    return false;
}

std::wstring Leaf(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    return SalWideFromUtf8(slash == std::string::npos ? path : path.substr(slash + 1));
}

VolumeEntry EntryOf(const Mount& m, VolumeKind kind)
{
    VolumeEntry e;
    e.path = SalWidePathFromPosix(m.point);
    e.kind = kind;
    e.fileSystem = SalWideFromUtf8(m.type);
    e.readOnly = HasOption(m.options, "ro");
    e.caseSensitive = kCaseInsensitive.count(m.type) == 0;
    if (kind != VolumeKind::SystemRoot && kind != VolumeKind::Home)
        e.label = Leaf(m.point);
    return e;
}
}

bool SalTreeMountIsLocal(const std::string& path)
{
#ifdef __APPLE__
    struct statfs fs{};
    return statfs(path.c_str(), &fs) == 0 && (fs.f_flags & MNT_LOCAL) != 0;
#else
    std::ifstream in("/proc/self/mountinfo");
    size_t longest = 0;
    bool local = false;
    for (std::string line; std::getline(in, line);)
    {
        Mount m;
        if (ParseLine(line, m) && (m.point == "/" || Under(path, m.point)) && m.point.size() >= longest)
        {
            longest = m.point.size();
            local = kNetwork.count(m.type) == 0 && m.type != "autofs";
        }
    }
    return in.eof() && local;
#endif
}

std::vector<VolumeEntry> SalVolumesFromMountInfo(const std::string& mountInfo, const std::string& home,
                                                 const std::function<bool(unsigned, unsigned)>& removable)
{
    std::map<std::string, Mount> byPoint;
    std::istringstream lines(mountInfo);
    for (std::string line; std::getline(lines, line);)
    {
        Mount m;
        if (ParseLine(line, m))
            byPoint[m.point] = m;
    }

    std::vector<VolumeEntry> out;
    const auto root = byPoint.find("/");
    if (root != byPoint.end())
        out.push_back(EntryOf(root->second, VolumeKind::SystemRoot));
    else
    {
        VolumeEntry e;
        e.path = L"/";
        e.kind = VolumeKind::SystemRoot;
        out.push_back(e);
    }
    const bool hasHome = !home.empty() && home[0] == '/' && home != "/";
    if (hasHome)
    {
        Mount holder = root != byPoint.end() ? root->second : Mount();
        for (const auto& [point, m] : byPoint)
            if (Under(home, point) && point.size() >= holder.point.size())
                holder = m;
        holder.point = home;
        out.push_back(EntryOf(holder, VolumeKind::Home));
    }
    for (const auto& [point, m] : byPoint)
    {
        if (point == "/" || (hasHome && point == home) || kPseudo.count(m.type) != 0 || SystemPlace(point) ||
            (RamDisk(m.type) && TemporaryPlace(point)))
            continue;
        VolumeKind kind = VolumeKind::Fixed;
        if (kNetwork.count(m.type) != 0)
            kind = VolumeKind::Network;
        else if (kOptical.count(m.type) != 0)
            kind = VolumeKind::Optical;
        else if (Under(point, "/media") || Under(point, "/run/media") || (removable && m.major != 0 && removable(m.major, m.minor)))
            kind = VolumeKind::Removable;
        out.push_back(EntryOf(m, kind));
    }
    return out;
}

namespace
{
#ifndef __APPLE__
bool ReadsOne(const std::string& file)
{
    std::ifstream in(file);
    int value = 0;
    return in >> value && value == 1;
}

bool RemovableBlockDevice(unsigned major, unsigned minor)
{
    const std::string device = "/sys/dev/block/" + std::to_string(major) + ":" + std::to_string(minor);
    if (access((device + "/partition").c_str(), F_OK) == 0)
        return ReadsOne(device + "/../removable");
    return ReadsOne(device + "/removable");
}

#else
const std::set<std::string> kMacPseudo = {"devfs", "autofs", "nullfs"};
const std::set<std::string> kMacNetwork = {"smbfs", "nfs", "afpfs", "webdav", "ftp", "macfuse.sshfs"};
const std::set<std::string> kMacOptical = {"cd9660", "udf", "cddafs"};

VolumeEntry MacEntry(const std::string& point, const struct statfs& fs, VolumeKind kind)
{
    VolumeEntry e;
    e.path = SalWidePathFromPosix(point);
    e.kind = kind;
    e.fileSystem = SalWideFromUtf8(fs.f_fstypename);
    e.readOnly = (fs.f_flags & MNT_RDONLY) != 0;
    e.caseSensitive = pathconf(point.c_str(), _PC_CASE_SENSITIVE) == 1;
    if (kind != VolumeKind::SystemRoot && kind != VolumeKind::Home)
        e.label = Leaf(point);
    return e;
}

std::vector<VolumeEntry> MacVolumes(const std::string& home)
{
    struct statfs* mounts = nullptr;
    const int count = getmntinfo(&mounts, MNT_NOWAIT);
    std::map<std::string, const struct statfs*> byPoint;
    for (int i = 0; i < count; i++)
        byPoint[mounts[i].f_mntonname] = &mounts[i];
    const auto root = byPoint.find("/");
    const auto data = byPoint.find("/System/Volumes/Data");
    const struct statfs* writable = data != byPoint.end() ? data->second : root != byPoint.end() ? root->second : nullptr;

    std::vector<VolumeEntry> out;
    if (writable != nullptr)
    {
        VolumeEntry e = MacEntry("/", *writable, VolumeKind::SystemRoot);
        e.caseSensitive = pathconf("/", _PC_CASE_SENSITIVE) == 1;
        out.push_back(e);
    }
    else
    {
        VolumeEntry e;
        e.path = L"/";
        e.kind = VolumeKind::SystemRoot;
        out.push_back(e);
    }
    const bool hasHome = !home.empty() && home[0] == '/' && home != "/";
    if (hasHome)
    {
        const struct statfs* holder = writable;
        std::string holderPoint = "/";
        for (const auto& [point, fs] : byPoint)
            if (point != "/" && Under(home, point) && point.size() >= holderPoint.size())
            {
                holder = fs;
                holderPoint = point;
            }
        if (holder != nullptr)
            out.push_back(MacEntry(home, *holder, VolumeKind::Home));
    }
    for (const auto& [point, fs] : byPoint)
    {
        const std::string type = fs->f_fstypename;
        if (point == "/" || (hasHome && point == home) || kMacPseudo.count(type) != 0 || Under(point, "/System") ||
            Under(point, "/dev") || Under(point, "/private"))
            continue;
        VolumeKind kind = VolumeKind::Fixed;
        if (kMacNetwork.count(type) != 0 || (fs->f_flags & MNT_LOCAL) == 0)
            kind = VolumeKind::Network;
        else if (kMacOptical.count(type) != 0)
            kind = VolumeKind::Optical;
        else if (Under(point, "/Volumes"))
            kind = VolumeKind::Removable;
        out.push_back(MacEntry(point, *fs, kind));
    }
    return out;
}
#endif

class PosixVolumes : public IVolumes
{
public:
    std::vector<VolumeEntry> EnumerateVolumes() override
    {
        std::string home;
        if (const char* h = std::getenv("HOME"); h != nullptr && h[0] == '/')
            home = h;
        else if (const passwd* pw = getpwuid(getuid()); pw != nullptr && pw->pw_dir != nullptr)
            home = pw->pw_dir;
        while (home.size() > 1 && home.back() == '/')
            home.pop_back();
#ifdef __APPLE__
        return MacVolumes(home);
#else
        std::ifstream in("/proc/self/mountinfo");
        std::stringstream text;
        text << in.rdbuf();
        return SalVolumesFromMountInfo(text.str(), home, RemovableBlockDevice);
#endif
    }
};

PosixVolumes g_posixVolumes;
}

std::vector<SmbMount> SalSmbMountsFromMountInfo(const std::string& mountInfo)
{
    std::vector<SmbMount> out;
    std::istringstream lines(mountInfo);
    for (std::string line; std::getline(lines, line);)
    {
        Mount m;
        if (!ParseLine(line, m) || (m.type != "cifs" && m.type != "smb3"))
            continue;
        const size_t host = m.source.find('/', 2);
        const size_t folder = host == std::string::npos ? host : m.source.find('/', host + 1);
        if (m.root != "/" && (folder == std::string::npos || m.source.substr(folder) != m.root))
            continue;
        SmbMount mount;
        std::string bytes;
        for (char c : m.source)
            bytes += c == '%' ? std::string("%25") : std::string(1, c);
        mount.source = SalWideFromUtf8(bytes);
        mount.point = SalWidePathFromPosix(m.point);
        std::istringstream options(m.superOptions);
        for (std::string o; std::getline(options, o, ',');)
            if (o.compare(0, 9, "username=") == 0)
                mount.user = SalWideFromUtf8(o.substr(9));
            else if (o.compare(0, 7, "domain=") == 0)
                mount.domain = SalWideFromUtf8(o.substr(7));
        out.push_back(mount);
    }
    return out;
}

std::vector<SmbMount> SalSmbMounts()
{
#ifdef __APPLE__
    std::vector<SmbMount> out;
    struct statfs* mounts = nullptr;
    const int count = getmntinfo(&mounts, MNT_NOWAIT);
    for (int i = 0; i < count; i++)
        if (std::string(mounts[i].f_fstypename) == "smbfs" && mounts[i].f_owner == getuid())
            out.push_back({SalWideFromUtf8(mounts[i].f_mntfromname), SalWidePathFromPosix(mounts[i].f_mntonname), std::wstring(), std::wstring()});
    return out;
#else
    std::ifstream in("/proc/self/mountinfo");
    std::stringstream text;
    text << in.rdbuf();
    return SalSmbMountsFromMountInfo(text.str());
#endif
}

IVolumes* GetPosixVolumes() { return &g_posixVolumes; }
