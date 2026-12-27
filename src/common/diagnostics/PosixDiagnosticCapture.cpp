// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixDiagnosticCapture.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <sys/socket.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#include <unistd.h>
#include <signal.h>
#include <poll.h>
#include <fcntl.h>
#include <unwind.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <new>
#include <sstream>
#include "plugins/shared/spl_vers.h"
#ifdef __APPLE__
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#else
#include <link.h>
#endif

namespace sally::diagnostics
{
namespace
{
struct Image { std::uint64_t base = 0, end = 0; char name[160]{}, symbols[160]{}; };
struct SharedState
{
    RuntimeContext runtime;
    std::atomic<unsigned> imageSequence{0};
    unsigned count = 0;
    std::array<Image,256> images;
};
struct Packet
{
    std::uint32_t magic = 0x53524431, phase = 0;
    std::int32_t signal = 0;
    std::uint32_t count = 0, reachedFault = 0, faultAddressKnown = 0;
    std::uint64_t pc = 0, address = 0, sp = 0, fp = 0;
    std::array<std::uint64_t,64> frames{};
};
static_assert(sizeof(Packet) < 4096, "Crash packet must fit in an atomic pipe write");
SharedState* shared = nullptr;
int eventPipe = -1, ackPipe = -1;
pid_t reporter = -1;
std::atomic_flag handling = ATOMIC_FLAG_INIT;
int fatalSignal = SIGABRT;
std::string programName;
std::array<unsigned char,65536> alternateStack;
std::array<struct sigaction,5> previousHandlers{};
constexpr int fatalSignals[] = {SIGSEGV,SIGABRT,SIGBUS,SIGILL,SIGFPE};
std::string Hex(std::uint64_t value) { std::ostringstream out; out << "0x" << std::hex << std::uppercase << value; return out.str(); }
std::string Bytes(const unsigned char* data, std::size_t size)
{
    std::ostringstream out; out << std::hex << std::setfill('0');
    for (std::size_t i=0;i<size;++i) out << std::setw(2) << static_cast<unsigned>(data[i]);
    return out.str();
}
void Text(char* output, std::size_t capacity, const std::string& value)
{
    const auto count=std::min(capacity-1,value.size()); std::memcpy(output,value.data(),count); output[count]=0;
}
void DefaultSignal(int signal)
{
    struct sigaction action{}; action.sa_handler=SIG_DFL; sigemptyset(&action.sa_mask); sigaction(signal,&action,nullptr);
}
ssize_t PipeWrite(int fd,const void* data,std::size_t length)
{
#ifdef MSG_NOSIGNAL
    return send(fd,data,length,MSG_NOSIGNAL);
#else
    return send(fd,data,length,0);
#endif
}
void Timeout(int)
{
    DefaultSignal(fatalSignal);
    sigset_t mask; sigemptyset(&mask); sigaddset(&mask,fatalSignal); sigprocmask(SIG_UNBLOCK,&mask,nullptr);
    kill(getpid(),fatalSignal); _exit(128+fatalSignal);
}
_Unwind_Reason_Code Unwind(_Unwind_Context* context, void* value)
{
    auto& packet=*static_cast<Packet*>(value);
    const auto pc=static_cast<std::uint64_t>(_Unwind_GetIP(context));
    if (pc==packet.pc || pc==packet.pc+1) packet.reachedFault=1;
    if (packet.reachedFault && pc && packet.count<packet.frames.size() && pc!=packet.pc)
        packet.frames[packet.count++]=pc;
    return packet.count>=packet.frames.size() ? _URC_END_OF_STACK : _URC_NO_REASON;
}
_Unwind_Reason_Code WarmUnwind(_Unwind_Context*,void*) { return _URC_END_OF_STACK; }
#ifdef __APPLE__
void DarwinFrames(Packet& packet, const ucontext_t& context)
{
    if (!packet.pc || !packet.sp)
        return;
    auto fp = packet.fp;
    struct FrameRecord { std::uint64_t previous, returnAddress; };
#if defined(__aarch64__)
    const auto lr = arm_thread_state64_get_lr(context.uc_mcontext->__ss);
    if (lr && lr != packet.pc)
        packet.frames[packet.count++] = lr;
#endif
    const auto first = fp;
    while (packet.count < packet.frames.size() && fp >= packet.sp &&
           fp - packet.sp < 8 * 1024 * 1024 && fp % alignof(FrameRecord) == 0)
    {
        FrameRecord frame{};
        mach_vm_size_t copied = 0;
        if (mach_vm_read_overwrite(mach_task_self(), fp, sizeof(frame),
                                   reinterpret_cast<mach_vm_address_t>(&frame), &copied) != KERN_SUCCESS ||
            copied != sizeof(frame) || !frame.returnAddress)
            break;
#if __has_feature(ptrauth_calls)
        frame.returnAddress = reinterpret_cast<std::uintptr_t>(ptrauth_strip(
            reinterpret_cast<void*>(frame.returnAddress), ptrauth_key_return_address));
#endif
        if (fp != first || packet.count == 1 || packet.frames[packet.count - 1] != frame.returnAddress)
            packet.frames[packet.count++] = frame.returnAddress;
        if (frame.previous <= fp)
            break;
        fp = frame.previous;
    }
    packet.reachedFault = packet.count > 1;
}
#endif
void Fatal(int signal, siginfo_t* information, void* original)
{
    if (handling.test_and_set(std::memory_order_relaxed)) { DefaultSignal(signal); return; }
    fatalSignal=signal;
    Packet packet; packet.phase=1; packet.signal=signal;
    if (information && information->si_code>0 && (signal==SIGSEGV || signal==SIGBUS || signal==SIGILL || signal==SIGFPE)) {
        packet.address=reinterpret_cast<std::uintptr_t>(information->si_addr); packet.faultAddressKnown=1;
    }
    const auto* context=static_cast<const ucontext_t*>(original);
#if defined(__APPLE__) && defined(__aarch64__)
    packet.pc=static_cast<std::uint64_t>(arm_thread_state64_get_pc(context->uc_mcontext->__ss));
    packet.sp=static_cast<std::uint64_t>(arm_thread_state64_get_sp(context->uc_mcontext->__ss));
    packet.fp=static_cast<std::uint64_t>(arm_thread_state64_get_fp(context->uc_mcontext->__ss));
#elif defined(__APPLE__) && defined(__x86_64__)
    packet.pc=context->uc_mcontext->__ss.__rip; packet.sp=context->uc_mcontext->__ss.__rsp; packet.fp=context->uc_mcontext->__ss.__rbp;
#elif defined(__aarch64__)
    packet.pc=context->uc_mcontext.pc; packet.sp=context->uc_mcontext.sp; packet.fp=context->uc_mcontext.regs[29];
#elif defined(__x86_64__)
    packet.pc=context->uc_mcontext.gregs[REG_RIP]; packet.sp=context->uc_mcontext.gregs[REG_RSP]; packet.fp=context->uc_mcontext.gregs[REG_RBP];
#endif
    packet.frames[0]=packet.pc; packet.count=packet.pc ? 1u : 0u;
    sigset_t blocked; sigemptyset(&blocked); sigaddset(&blocked,SIGPIPE); sigprocmask(SIG_BLOCK,&blocked,nullptr);
    const auto sent=PipeWrite(eventPipe,&packet,sizeof(packet));
    struct sigaction timeout{}; timeout.sa_handler=Timeout; sigemptyset(&timeout.sa_mask); sigaction(SIGALRM,&timeout,nullptr);
    alarm(5);
    if (sent==sizeof(packet)) {
        _Unwind_Backtrace(Unwind,&packet);
#ifdef __APPLE__
        if (packet.count <= 1)
            DarwinFrames(packet, *context);
#endif
        packet.phase=2;
        const auto ignored=PipeWrite(eventPipe,&packet,sizeof(packet)); (void)ignored;
        char ack=0; const auto readAck=read(ackPipe,&ack,1); (void)readAck;
    }
    alarm(0);
    for (std::size_t index=0;index<std::size(fatalSignals);++index)
        if (fatalSignals[index]==signal) {
            const auto& previous=previousHandlers[index];
            if (previous.sa_handler!=SIG_DFL && previous.sa_handler!=SIG_IGN) {
                if (previous.sa_flags&SA_SIGINFO) previous.sa_sigaction(signal,information,original);
                else previous.sa_handler(signal);
            }
            break;
        }
    DefaultSignal(signal);
    kill(getpid(),signal);
}
#ifndef __APPLE__
int AddImage(dl_phdr_info* module, std::size_t, void* value)
{
    auto& state=*static_cast<SharedState*>(value);
    if (state.count==state.images.size()) return 0;
    Image image;
    image.base=std::numeric_limits<std::uint64_t>::max();
    for (unsigned i=0;i<module->dlpi_phnum;++i) {
        const auto& header=module->dlpi_phdr[i];
        if (header.p_type==PT_LOAD) { image.base=std::min(image.base,static_cast<std::uint64_t>(module->dlpi_addr+header.p_vaddr)); image.end=std::max(image.end,static_cast<std::uint64_t>(module->dlpi_addr+header.p_vaddr+header.p_memsz)); }
        if (header.p_type==PT_NOTE && header.p_memsz<1024*1024) {
            const auto* begin=reinterpret_cast<const unsigned char*>(module->dlpi_addr+header.p_vaddr);
            std::size_t offset=0;
            while (offset+sizeof(ElfW(Nhdr))<=header.p_memsz) {
                const auto* note=reinterpret_cast<const ElfW(Nhdr)*>(begin+offset); offset+=sizeof(*note);
                const std::size_t nameSize=(static_cast<std::size_t>(note->n_namesz)+3)&~std::size_t(3);
                const std::size_t dataSize=(static_cast<std::size_t>(note->n_descsz)+3)&~std::size_t(3);
                if (nameSize>header.p_memsz-offset || dataSize>header.p_memsz-offset-nameSize) break;
                if (note->n_type==NT_GNU_BUILD_ID && note->n_namesz==4 && std::memcmp(begin+offset,"GNU",4)==0 && note->n_descsz<=64)
                    Text(image.symbols,sizeof(image.symbols),"ELF-"+Bytes(begin+offset+nameSize,note->n_descsz));
                offset+=nameSize+dataSize;
            }
        }
    }
    Text(image.name,sizeof(image.name),ModuleBasename(module->dlpi_name && *module->dlpi_name ? module->dlpi_name : programName));
    if (image.base<image.end) state.images[state.count++]=image;
    return 0;
}
#endif
std::vector<Image> Images()
{
    if (!shared) return {};
    for (unsigned attempt=0;attempt<5;++attempt) {
        const auto before=shared->imageSequence.load(std::memory_order_acquire);
        if (before&1) { usleep(1000); continue; }
        const auto count=std::min<unsigned>(shared->count,shared->images.size());
        std::vector<Image> images(shared->images.begin(),shared->images.begin()+count);
        if (before==shared->imageSequence.load(std::memory_order_acquire)) return images;
    }
    return {};
}
Report Facts()
{
    Report report; report.id=NewReportId(); report.created=UtcNow(); report.frontend="Qt";
    report.build=BuildIdentity(); report.version=VERSINFO_SALAMANDER_VERSION;
    struct utsname system{};
    if (uname(&system)==0) { report.os=std::string(system.sysname)+" "+system.release; report.architecture=system.machine; }
#ifdef __APPLE__
    char product[128]{}; std::size_t productSize=sizeof(product);
    if (sysctlbyname("kern.osproductversion",product,&productSize,nullptr,0)==0 && product[0])
        report.os=std::string("macOS ")+product+" ("+report.os+")";
#endif
    if (shared) report.actions=RecentActions(shared->runtime.history);
    for (const auto& image:Images()) report.modules.push_back({image.name,image.symbols[0] ? image.symbols : "unavailable (image has no build identity)"});
    return report;
}
void WriteCrash(const Packet& packet)
{
    auto report=Facts(); report.exception=packet.signal ? "signal "+std::to_string(packet.signal) : "unexpected process termination";
    report.faultAddress=packet.faultAddressKnown ? Hex(packet.address) : std::string();
    report.dumpStatus="unavailable"; report.dumpReason="OS core or crash-log policy applies; private context snapshot captured";
    const auto images=Images();
    auto resolve=[&](std::uint64_t pc) {
        Frame frame{"unavailable",Hex(pc),"unavailable (module not found)"};
        for (const auto& image:images) if (pc>=image.base && pc<image.end) { frame={image.name,Hex(pc-image.base),image.symbols}; break; }
        return frame;
    };
    const auto fault=resolve(packet.pc); report.faultModule=fault.module; report.faultOffset=fault.offset;
    for (unsigned index=0;index<std::min<unsigned>(packet.count,packet.frames.size());++index)
    {
        auto frame = resolve(packet.frames[index]);
#ifdef __APPLE__
        if (index && frame.module == "unavailable")
            continue;
#endif
        report.frames.push_back(frame);
    }
    const bool captured = packet.reachedFault && report.frames.size() > 1;
    report.stackStatus=captured ? "captured" : "partial";
    report.stackReason=captured ? "original signal context reached by unwinder" : "fault instruction captured; fault-context unwind unavailable";
    if (!packet.pc) { report.stackStatus="unavailable"; report.stackReason="process ended without a signal context"; }
    const auto base=PosixDiagnosticDirectory()/std::filesystem::u8path("Sally-crash-"+report.id);
    std::filesystem::create_directories(base.parent_path());
    const auto privatePath=WithSuffix(base,".PRIVATE.txt");
    std::ofstream raw(privatePath,std::ios::binary);
    raw<<"PRIVATE diagnostic context\nSignal: "<<packet.signal<<"\nPC: "<<Hex(packet.pc)<<"\nSP: "<<Hex(packet.sp)<<"\nFP: "<<Hex(packet.fp)<<"\nFault address: "<<Hex(packet.address)<<'\n';
    for (unsigned index=0;index<std::min<unsigned>(packet.count,packet.frames.size());++index) raw<<Hex(packet.frames[index])<<'\n';
    raw.close();
    std::error_code ec; std::filesystem::permissions(privatePath,std::filesystem::perms::owner_read|std::filesystem::perms::owner_write,std::filesystem::perm_options::replace,ec);
    SaveReport(base,report);
    CreatePrivateArchive(base);
}
void Worker(int events,int acknowledgements)
{
    for (int fd=0;fd<3;++fd) if (fd!=events && fd!=acknowledgements) close(fd);
    Packet packet{}; std::size_t received=0;
    while (received<sizeof(packet)) {
        const auto count=read(events,reinterpret_cast<char*>(&packet)+received,sizeof(packet)-received);
        if (count<0 && errno==EINTR) continue;
        if (count<=0) { packet={}; packet.phase=1; break; }
        received+=static_cast<std::size_t>(count);
    }
    if (received==sizeof(packet) && packet.magic==0x53524431 && packet.phase==0) _exit(0);
    if (packet.magic!=0x53524431) _exit(1);
    struct pollfd wait{events,POLLIN,0};
    if (poll(&wait,1,1500)>0 && (wait.revents&POLLIN)) {
        Packet complete{}; std::size_t size=0;
        while (size<sizeof(complete)) {
            if (poll(&wait,1,100)>0 && (wait.revents&POLLIN)) {
                const auto count=read(events,reinterpret_cast<char*>(&complete)+size,sizeof(complete)-size);
                if (count<0 && errno==EINTR) continue;
                if (count<=0) break;
                size+=static_cast<std::size_t>(count);
            } else break;
        }
        if (size==sizeof(complete) && complete.magic==packet.magic && complete.phase==2) packet=complete;
    }
    try { WriteCrash(packet); } catch (...) {   }
    const char ack=1; const auto ignored=PipeWrite(acknowledgements,&ack,1); (void)ignored;
    _exit(0);
}
}
std::filesystem::path PosixDiagnosticDirectory()
{
    if (const char* explicitPath=std::getenv("SALLY_DIAGNOSTIC_DIRECTORY"); explicitPath && *explicitPath) return std::filesystem::u8path(explicitPath);
    const char* home=std::getenv("HOME");
#ifdef __APPLE__
    return std::filesystem::u8path(home ? home : ".")/"Library/Application Support/Open Salamander";
#else
    if (const char* data=std::getenv("XDG_DATA_HOME"); data && *data) return std::filesystem::u8path(data)/"Open Salamander";
    return std::filesystem::u8path(home ? home : ".")/".local/share/Open Salamander";
#endif
}
void RefreshPosixDiagnosticModules()
{
    if (!shared) return;
    shared->imageSequence.fetch_add(1,std::memory_order_acq_rel); shared->count=0;
#ifdef __APPLE__
    for (std::uint32_t index=0;index<_dyld_image_count() && shared->count<shared->images.size();++index) {
        const auto* header=_dyld_get_image_header(index);
        if (!header || header->magic!=MH_MAGIC_64) continue;
        const auto* wide=reinterpret_cast<const mach_header_64*>(header);
        const auto* command=reinterpret_cast<const unsigned char*>(wide+1);
        Image image; image.base=std::numeric_limits<std::uint64_t>::max();
        const auto slide=_dyld_get_image_vmaddr_slide(index);
        for (std::uint32_t item=0;item<wide->ncmds;++item) {
            const auto* load=reinterpret_cast<const load_command*>(command);
            if (load->cmdsize<sizeof(load_command)) break;
            if (load->cmd==LC_SEGMENT_64) {
                const auto* segment=reinterpret_cast<const segment_command_64*>(load);
                if (segment->initprot) { image.base=std::min(image.base,static_cast<std::uint64_t>(segment->vmaddr+slide)); image.end=std::max(image.end,static_cast<std::uint64_t>(segment->vmaddr+slide+segment->vmsize)); }
            } else if (load->cmd==LC_UUID) Text(image.symbols,sizeof(image.symbols),"MachO-"+Bytes(reinterpret_cast<const uuid_command*>(load)->uuid,16));
            command+=load->cmdsize;
        }
        Text(image.name,sizeof(image.name),ModuleBasename(_dyld_get_image_name(index)));
        if (image.base<image.end) shared->images[shared->count++]=image;
    }
#else
    dl_iterate_phdr(AddImage,shared);
#endif
    shared->imageSequence.fetch_add(1,std::memory_order_release);
}
bool StartPosixDiagnostics(const char* executable)
{
    if (shared) return true;
    std::error_code directoryError;
    const auto folder=PosixDiagnosticDirectory();
    std::filesystem::create_directories(folder,directoryError);
    if (!directoryError) std::filesystem::permissions(folder,std::filesystem::perms::owner_all,std::filesystem::perm_options::replace,directoryError);
    if (directoryError) return false;
    programName=executable ? executable : "sally-qt";
    void* memory=mmap(nullptr,sizeof(SharedState),PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if (memory==MAP_FAILED) return false;
    shared=new(memory) SharedState();
    Text(shared->runtime.build,sizeof(shared->runtime.build),BuildIdentity());
    Text(shared->runtime.frontend,sizeof(shared->runtime.frontend),"Qt");
    RefreshPosixDiagnosticModules();
    int events[2],acknowledgements[2];
    if (socketpair(AF_UNIX,SOCK_STREAM,0,events)!=0) { munmap(shared,sizeof(SharedState)); shared=nullptr; return false; }
    if (socketpair(AF_UNIX,SOCK_STREAM,0,acknowledgements)!=0) { close(events[0]); close(events[1]); munmap(shared,sizeof(SharedState)); shared=nullptr; return false; }
    for (auto fd:{events[0],events[1],acknowledgements[0],acknowledgements[1]})
        fcntl(fd,F_SETFD,fcntl(fd,F_GETFD)|FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    const int noSignal=1;
    for (auto fd:{events[0],events[1],acknowledgements[0],acknowledgements[1]}) setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&noSignal,sizeof(noSignal));
#endif
    _Unwind_Backtrace(WarmUnwind,nullptr);
    reporter=fork();
    if (reporter==0) { close(events[1]); close(acknowledgements[0]); Worker(events[0],acknowledgements[1]); }
    if (reporter<0) { for (auto fd:{events[0],events[1],acknowledgements[0],acknowledgements[1]}) close(fd); munmap(shared,sizeof(SharedState)); shared=nullptr; return false; }
    close(events[0]); close(acknowledgements[1]); eventPipe=events[1]; ackPipe=acknowledgements[0];
    activeHistory.store(&shared->runtime.history,std::memory_order_release);
    stack_t stack{}; stack.ss_sp=alternateStack.data(); stack.ss_size=alternateStack.size(); sigaltstack(&stack,nullptr);
    struct sigaction action{}; action.sa_sigaction=Fatal; sigemptyset(&action.sa_mask); action.sa_flags=SA_SIGINFO|SA_ONSTACK;
    for (std::size_t i=0;i<std::size(fatalSignals);++i) sigaction(fatalSignals[i],&action,&previousHandlers[i]);
    return true;
}
void StopPosixDiagnostics()
{
    if (!shared) return;
    for (std::size_t i=0;i<std::size(fatalSignals);++i) sigaction(fatalSignals[i],&previousHandlers[i],nullptr);
    Packet normal; normal.phase=0;
    const auto ignored=PipeWrite(eventPipe,&normal,sizeof(normal)); (void)ignored;
    close(eventPipe); close(ackPipe);
    while (waitpid(reporter,nullptr,0)<0 && errno==EINTR) {}
    activeHistory.store(&localHistory,std::memory_order_release);
    munmap(shared,sizeof(SharedState)); shared=nullptr; eventPipe=ackPipe=-1; reporter=-1;
}
Report CapturePosixManualReport(const std::string& version)
{
    RefreshPosixDiagnosticModules();
    auto report=Facts(); report.kind="manual"; report.version=version; report.exception="none (manual report)";
    report.stackStatus="not-requested"; report.stackReason="live manual report";
    report.dumpStatus="not-requested"; report.dumpReason="live manual report";
    return report;
}
}
