// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include "common/update/QtPackage.h"
#include "common/update/QtUpdatePrepare.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

class QProcess;
class QThread;

namespace sally::qt
{
class QtUpdateWindow final : public QtDialogHost
{
public:
    QtUpdateWindow(std::shared_ptr<const CLanguageCatalog> updater, const CLanguageCatalog& sally, bool offerSupport,
                   const std::wstring& feedUrl, const QtControlPainter& painter, QWidget* owner);
    ~QtUpdateWindow() override;

    std::function<void()> supportSally;
    std::function<void()> supporterKey;
    std::function<void(const std::wstring& url)> openAddress;
    std::function<std::string()> supporterToken;
    std::function<void()> closeForUpdate;

    void Check();
    void CheckSilently();
    void Closed();
    std::function<void(int exitCode)> silentDone;
    void ShowWhatsNew(const std::wstring& installRoot);
    void Command(std::uint32_t id) override;

protected:
    void ClientResized() override;

private:
    enum class View
    {
        Checking,
        Newer,
        UpToDate,
        Failed,
    };
    std::wstring U(unsigned id) const;
    std::wstring S(unsigned id) const;
    std::wstring Format(unsigned id, const std::wstring& value) const;
    void Show(View view);
    void Layout();
    void Answered(int exitCode, bool started, const std::string& body, const std::string& error);
    bool CanInstall() const;
    void StartInstall();
    void Prepared(bool ok, const Sally::Update::QtPrepared& prepared);
    void StartHelper(const Sally::Update::QtPrepared& prepared);
    void StopInstall(const std::wstring& why);

    std::shared_ptr<const CLanguageCatalog> updater_;
    const CLanguageCatalog& sally_;
    bool offerSupport_;
    std::wstring feedUrl_;
    View view_ = View::Checking;
    bool offline_ = false;
    std::wstring releasePage_;
    std::wstring package_;
    Sally::Update::QtReleaseCheck release_;
    std::wstring installRoot_;
    bool closed_ = false;
    bool installing_ = false;
    std::atomic<bool> cancel_{false};
    QThread* worker_ = nullptr;
    QProcess* fetch_ = nullptr;
    bool silent_ = false;
    void SilentEnd(int exitCode);
};
}
