// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <iosfwd>
#include <vector>

namespace sally::qt
{
class QtLanguage;
class QtLifecycleTrace;
class QtMainFrame;
class QtStartupContext;
struct QtMainFrameSpec;

class QtStartupExtension
{
public:
    virtual ~QtStartupExtension() = default;
    virtual void Configure(const QtStartupContext& context) = 0;
    virtual void BeforeFrame(QtMainFrameSpec& spec, const QtLanguage& language) { (void)spec, (void)language; }
    virtual void AfterShow(QtMainFrame& frame, QtLifecycleTrace& trace) { (void)frame, (void)trace; }
    virtual void AfterRebuild(QtMainFrame& frame, QtLifecycleTrace& trace) { (void)frame, (void)trace; }
    virtual bool RunsEventLoop() const { return true; }
    virtual int ExitCode(int exitCode) const { return exitCode; }
    virtual std::ostream* TraceOutput() const { return nullptr; }
};

void RegisterQtStartupExtension(QtStartupExtension& extension);
const std::vector<QtStartupExtension*>& QtStartupExtensions();
}
