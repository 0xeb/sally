// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtApplicationLifecycle.h"
#include "QtLifecycleTrace.h"
#include "QtStartupContext.h"
#include "QtStartupExtension.h"
#include "../platform/QtPlatformBootstrap.h"

#include <ostream>
#include <string>
#include <vector>

int main(int argc, char* argv[])
{
    sally::qt::QtLifecycleTrace trace;
    std::vector<std::string> arguments = sally::qt::QtPlatformBootstrap::Utf8Arguments(argc, argv);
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
