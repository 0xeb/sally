// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtApplicationLifecycle.h"
#include "QtLifecycleTrace.h"
#include "QtStartupContext.h"
#include "QtStartupExtension.h"
#include "../platform/QtPlatformBootstrap.h"
#include "../update/QtUpdateApply.h"

#include <ostream>
#include <iostream>
#include <string>
#include <vector>
#ifndef _WIN32
#include "common/diagnostics/PosixDiagnosticCapture.h"
#endif

int main(int argc, char* argv[])
{
#ifndef _WIN32
    struct DiagnosticLifetime {
        DiagnosticLifetime(const char* executable) {
            if (!sally::diagnostics::StartPosixDiagnostics(executable))
                std::cerr << "Sally crash reporting could not be initialized; OS crash handling remains active.\n";
        }
        ~DiagnosticLifetime() { sally::diagnostics::StopPosixDiagnostics(); }
    } diagnostics(argc ? argv[0] : nullptr);
#endif
    sally::qt::QtLifecycleTrace trace;
    std::vector<std::string> arguments = sally::qt::QtPlatformBootstrap::Utf8Arguments(argc, argv);
    if (sally::qt::QtIsUpdateApply(arguments))
        return sally::qt::QtRunUpdateApply(argc, argv, arguments);
    std::vector<char*> pointers;
    for (std::string& argument : arguments)
    {
        pointers.push_back(argument.data());
    }
    const sally::qt::QtStartupContext startupContext =
        sally::qt::QtStartupContext::FromArguments(static_cast<int>(pointers.size()), pointers.data());
    trace.Add("startup.context.ready");
    for (sally::qt::QtStartupExtension* extension : sally::qt::QtStartupExtensions())
        extension->Configure(startupContext);

    int exitCode = 1;
    {
        sally::qt::QtPlatformBootstrap bootstrap(trace);
        if (bootstrap.IsReady())
        {
            sally::qt::QtApplicationLifecycle lifecycle(startupContext, bootstrap, trace);
            exitCode = lifecycle.Run();
        }
    }

    trace.Add("lifecycle.complete");
    for (sally::qt::QtStartupExtension* extension : sally::qt::QtStartupExtensions())
        if (std::ostream* out = extension->TraceOutput())
        {
            trace.Write(*out);
            out->flush();
        }
    return exitCode;
}
