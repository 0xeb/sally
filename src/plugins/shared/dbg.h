// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#pragma once

#include "common/SalThread.h"

#include "common/SalLock.h"

#include "narrow_printf_format.h"

#include <string>

// definitions of macros TRACE_I, TRACE_IW, TRACE_E, TRACE_EW, TRACE_C, TRACE_CW and CALL_STACK_MESSAGEXXX for plugins,
// in the plugin you need to define variable SalamanderDebug (type see below) and
// in SalamanderPluginEntry initialize this variable:
// SalamanderDebug = salamander->GetSalamanderDebug();
//
// TRACE is enabled by defining TRACE_ENABLE
// CALL-STACK is disabled by defining CALLSTK_DISABLE

// WARNING: TRACE_C must not be used in DllMain of libraries, nor in any code that
//          is called from DllMain, otherwise a deadlock will occur, see implementation
//        C__Trace::SendMessageToServer

// CALLSTK_MEASURETIMES macro - enables measuring time spent preparing call-stack messages (measures ratio against
//                              total function runtime)
//                              WARNING: must be enabled for each plugin separately
// CALLSTK_DISABLEMEASURETIMES macro - suppresses measuring time spent preparing call-stack messages in DEBUG builds

// overview of macro types: (all are non-empty only if CALLSTK_DISABLE is not defined)
// CALL_STACK_MESSAGE - normal call-stack macro
// SLOW_CALL_STACK_MESSAGE - call-stack macro that ignores any code slowdown (use
//                           where we know it slows code significantly but still need it)
// DEBUG_SLOW_CALL_STACK_MESSAGE - call-stack macro that is empty in release, in DEBUG builds
//                                 behaves like SLOW_CALL_STACK_MESSAGE (use where we are
//                                 willing to ignore slowdown only in debug builds; release stays fast)

// global variable with CSalamanderDebugAbstract interface
extern CSalamanderDebugAbstract* SalamanderDebug;

// copy from spl_com.h: global variable with Salamander version in which this plugin is loaded
extern int SalamanderVersion;

#ifndef __WFILE__
#define __WFILE__WIDEN2(x) L##x
#define __WFILE__WIDEN(x) __WFILE__WIDEN2(x)
#define __WFILE__ __WFILE__WIDEN(__FILE__)
#endif // __WFILE__

//*****************************************************************************
//
// C__StringStreamBuf
//

class C__StringStreamBuf : public std::streambuf
{
private:
    enum
    {
        MINSIZE = 32,
        STARTSIZE = 100
    };

public:
    // allocate new character array and setup pointers in base class
    C__StringStreamBuf()
    {
        char* ptr = static_cast<char*>(GlobalAlloc(GMEM_FIXED, STARTSIZE));
        setp(ptr, ptr + STARTSIZE);
    }

    // discard any allocated buffer and clear pointers
    virtual ~C__StringStreamBuf()
    {
        GlobalFree(pbase());
        setp(0, 0);
    }

    // return pointer to the beginning of the data, terminated by null
    const char* c_str()
    {
        // add trailing null
        sputc('\0');

        // decrement the pointer back, trailing null is not part of the data
        pbump(-1);

        // and return the data
        return static_cast<const char*>(pbase());
    }

    // return the length of the string currently in the buffer
    size_t length() const
    {
        return pptr() - pbase();
    }

    // just reset pointers to pretend the buffer is empty
    void erase()
    {
        pbump(-static_cast<int>(length()));
    }

protected:
    // store the element in the buffer, growing it if neccessary
    virtual int_type overflow(int_type element = traits_type::eof())
    {
        // if EOF, just return success
        if (traits_type::eq_int_type(traits_type::eof(), element))
            return traits_type::not_eof(element);

        // grow the buffer, if needed
        if (pptr() == 0 || epptr() <= pptr())
        {
            // grow by 50 per cent
            size_t oldsize = pptr() == 0 ? 0 : epptr() - pbase();
            size_t newsize = oldsize;
            size_t inc = newsize / 2 < MINSIZE ? MINSIZE : newsize / 2;

            // if increment causes overflow, halve it
            while (0 < inc && INT_MAX - inc < newsize)
                inc /= 2;

            // buffer too large
            if (0 >= inc)
                return traits_type::eof();

            // allocate new character array
            newsize += inc;
            char* ptr = static_cast<char*>(GlobalAlloc(GMEM_FIXED, newsize));
            if (ptr == 0)
                return traits_type::eof();

            // copy data and dealocate old buffer, if neccessary
            if (pbase())
            {
#if defined(__BORLANDC__) || !defined(_MSC_VER)
                traits_type::copy(ptr, pbase(), oldsize);
#else  // __BORLANDC__
                traits_type::_Copy_s(ptr, newsize, pbase(), oldsize);
#endif // __BORLANDC__
                GlobalFree(pbase());
            }

            // update pointers
            setp(ptr, ptr + newsize);
            pbump((int)oldsize); // FIXME_X64 - is casting to (int) OK?
        }

        // store the character
        *pptr() = traits_type::to_char_type(element);
        pbump(1);

        // return success
        return element;
    }
};

//*****************************************************************************
//
// C__StringStreamBufW
//

class C__StringStreamBufW : public std::wstreambuf
{
private:
    enum
    {
        MINSIZE = 32,
        STARTSIZE = 100
    };

public:
    // allocate new character array and setup pointers in base class
    C__StringStreamBufW()
    {
        wchar_t* ptr = static_cast<wchar_t*>(GlobalAlloc(GMEM_FIXED, sizeof(wchar_t) * STARTSIZE));
        setp(ptr, ptr + STARTSIZE);
    }

    // discard any allocated buffer and clear pointers
    virtual ~C__StringStreamBufW()
    {
        GlobalFree(pbase());
        setp(0, 0);
    }

    // return pointer to the beginning of the data, terminated by null
    const wchar_t* c_str()
    {
        // add trailing null
        sputc(L'\0');

        // decrement the pointer back, trailing null is not part of the data
        pbump(-1);

        // and return the data
        return static_cast<const wchar_t*>(pbase());
    }

    // return the length of the string currently in the buffer
    size_t length() const
    {
        return pptr() - pbase();
    }

    // just reset pointers to pretend the buffer is empty
    void erase()
    {
        pbump(-static_cast<int>(length()));
    }

protected:
    // store the element in the buffer, growing it if neccessary
    virtual int_type overflow(int_type element = traits_type::eof())
    {
        // if EOF, just return success
        if (traits_type::eq_int_type(traits_type::eof(), element))
            return traits_type::not_eof(element);

        // grow the buffer, if needed
        if (pptr() == 0 || epptr() <= pptr())
        {
            // grow by 50 per cent
            size_t oldsize = pptr() == 0 ? 0 : epptr() - pbase();
            size_t newsize = oldsize;
            size_t inc = newsize / 2 < MINSIZE ? MINSIZE : newsize / 2;

            // if increment causes overflow, halve it
            while (0 < inc && INT_MAX - inc < newsize)
                inc /= 2;

            // buffer too large
            if (0 >= inc)
                return traits_type::eof();

            // allocate new character array
            newsize += inc;
            wchar_t* ptr = static_cast<wchar_t*>(GlobalAlloc(GMEM_FIXED, sizeof(wchar_t) * newsize));
            if (ptr == 0)
                return traits_type::eof();

            // copy data and dealocate old buffer, if neccessary
            if (pbase())
            {
#if defined(__BORLANDC__) || !defined(_MSC_VER)
                traits_type::copy(ptr, pbase(), oldsize);
#else  // __BORLANDC__
                traits_type::_Copy_s(ptr, newsize, pbase(), oldsize);
#endif // __BORLANDC__
                GlobalFree(pbase());
            }

            // update pointers
            setp(ptr, ptr + newsize);
            pbump((int)oldsize);
        }

        // store the character
        *pptr() = traits_type::to_char_type(element);
        pbump(1);

        // return success
        return element;
    }
};

//*****************************************************************************
//
// C__TraceStream
//

class C__TraceStream : public std::ostream
{
private:
    std::ostream& operator<<(const wchar_t* str) { return *this; }

public:
    C__TraceStream(C__StringStreamBuf* buf) : std::ostream(buf) {}

    std::ostream& operator<<(bool v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(char v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(unsigned char v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(short v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(unsigned short v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(int v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(unsigned int v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(long v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(unsigned long v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(long long v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(unsigned long long v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(float v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(double v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(long double v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(const void* v) { return static_cast<std::ostream&>(*this) << v; }
    std::ostream& operator<<(const char* v) { return static_cast<std::ostream&>(*this) << v; }
};

//*****************************************************************************
//
// C__TraceStreamW
//

class C__TraceStreamW : public std::wostream
{
private:
    std::wostream& operator<<(const char* str) { return *this; }

public:
    C__TraceStreamW(C__StringStreamBufW* buf) : std::wostream(buf) {}

    std::wostream& operator<<(bool v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(char v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(unsigned char v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(wchar_t v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(short v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(unsigned short v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(int v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(unsigned int v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(long v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(unsigned long v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(long long v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(unsigned long long v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(float v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(double v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(long double v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(const void* v) { return static_cast<std::wostream&>(*this) << v; }
    std::wostream& operator<<(const wchar_t* v) { return static_cast<std::wostream&>(*this) << v; }
};

// NOT SUPPORTED (just to produce link error)
// if error occurs, it may be invalid combination of WCHAR / char usage in TRACE macros
std::ostream& operator<<(std::ostream& out, const wchar_t* str);
std::wostream& operator<<(std::wostream& out, const char* str);

//
// ****************************************************************************
// CWStr
//
// Helper class for using TRACE in templates with char and WCHAR string types.
// Converts both string types to WCHAR string (for char string it allocates WCHAR string,
// for WCHAR string it just passes same string).

class CWStr
{
protected:
    BOOL IsOK;
    BOOL OwnsStr;
    std::wstring OwnedStr;
    const WCHAR* Str;

public:
    CWStr(const char* s);
    CWStr(const WCHAR* s)
    {
        IsOK = TRUE;
        OwnsStr = FALSE;
        Str = s;
    }
    ~CWStr() = default;

    const WCHAR* c_str() const { return IsOK ? (OwnsStr ? OwnedStr.c_str() : Str) : L"Error in CWStr()"; }
};

//
// ****************************************************************************
// TRACE
//

#ifndef TRACE_ENABLE

// to avoid problems with semicolons in the macros defined below

// Bypasses a clang-format bug in version 19.1.5 (part of Visual Studio 2022 17.14).
// clang-format off
inline void __TraceEmptyFunction() {}
// clang-format on

#define TRACE_MI(file, line, str) __TraceEmptyFunction()
#define TRACE_MIW(file, line, str) __TraceEmptyFunction()
#define TRACE_I(str) __TraceEmptyFunction()
#define TRACE_IW(str) __TraceEmptyFunction()
#define TRACE_W(str) __TraceEmptyFunction()
#define TRACE_WW(str) __TraceEmptyFunction()
#define TRACE_ME(file, line, str) __TraceEmptyFunction()
#define TRACE_MEW(file, line, str) __TraceEmptyFunction()
#define TRACE_E(str) __TraceEmptyFunction()
#define TRACE_EW(str) __TraceEmptyFunction()
// when the program crashes via DebugBreak() it is not possible to trace where the
// TRACE_C/TRACE_MC call is, because the exception address is somewhere in ntdll.dll
// and the Stack Back Trace section in the bug report may contain nonsense if the
// function calling TRACE_C/TRACE_MC does not use the old simple model
// of saving and working with EBP/ESP; however even in that case only the address
// of where this function was called is present (not the address of TRACE_C/TRACE_MC),
// so for now we use the old primitive crash method
// by writing to NULL
//#define TRACE_MC(file, line, str) DebugBreak()
//#define TRACE_MCW(file, line, str) DebugBreak()
//#define TRACE_C(str) DebugBreak()
//#define TRACE_CW(str) DebugBreak()
#ifdef _WIN32
#define TRACE_MC(file, line, str) (*((int*)NULL) = 0x666)
#define TRACE_MCW(file, line, str) (*((int*)NULL) = 0x666)
#define TRACE_C(str) (*((int*)NULL) = 0x666)
#define TRACE_CW(str) (*((int*)NULL) = 0x666)
#else // POSIX: the same stop at the caller's place, without a write through null (undefined behaviour)
#define TRACE_MC(file, line, str) __builtin_trap()
#define TRACE_MCW(file, line, str) __builtin_trap()
#define TRACE_C(str) __builtin_trap()
#define TRACE_CW(str) __builtin_trap()
#endif
#define ConnectToTraceServer() __TraceEmptyFunction()
#define SetTraceThreadName(name) __TraceEmptyFunction()
#define SetTraceThreadNameW(name) __TraceEmptyFunction()
// TRACE_I/TRACE_E etc. are no-ops here, so nothing actually reaches GetTrace() - kept callable
// unconditionally so shared code (e.g. C__Handles::~C__Handles) doesn't need its own #ifdef.
inline bool IsTraceAlive() { return false; }

#else // TRACE_ENABLE

// info-trace, manually specified position in the file
// IsTraceAlive() guard - see common/trace.h's own copy of this comment for the
// full rationale (a real, observed crash: GetTrace() torn down while something else - here,
// potentially any thread in this plugin's own DLL - still calls TRACE_I/TRACE_E). Every real call
// site discards the result already, so folding both branches to (void) is safe.
#define TRACE_MI(file, line, str) \
    (IsTraceAlive() ? (void)((GetTrace().CriticalSection.Enter(), GetTrace().OStream() << str, \
                             GetTrace()) \
                                .SetInfo(file, line) \
                                .SendMessageToServer(TRUE)) \
                    : (void)0)

#define TRACE_MIW(file, line, str) \
    (IsTraceAlive() ? (void)((GetTrace().CriticalSection.Enter(), GetTrace().OStreamW() << str, \
                             GetTrace()) \
                                .SetInfoW(file, line) \
                                .SendMessageToServer(TRUE, TRUE)) \
                    : (void)0)

// info-trace
#define TRACE_I(str) TRACE_MI(__FILE__, __LINE__, str)
#define TRACE_IW(str) TRACE_MIW(__WFILE__, __LINE__, str)

// warning-trace (obsolete)
#define TRACE_W(str) TRACE_I(str)
#define TRACE_WW(str) TRACE_IW(str)

// error-trace, manually specified position in the file
// Same IsTraceAlive() guard as TRACE_MI/TRACE_MIW above.
#define TRACE_ME(file, line, str) \
    (IsTraceAlive() ? (void)((GetTrace().CriticalSection.Enter(), GetTrace().OStream() << str, \
                             GetTrace()) \
                                .SetInfo(file, line) \
                                .SendMessageToServer(FALSE)) \
                    : (void)0)

#define TRACE_MEW(file, line, str) \
    (IsTraceAlive() ? (void)((GetTrace().CriticalSection.Enter(), GetTrace().OStreamW() << str, \
                             GetTrace()) \
                                .SetInfoW(file, line) \
                                .SendMessageToServer(FALSE, TRUE)) \
                    : (void)0)

// error-trace
#define TRACE_E(str) TRACE_ME(__FILE__, __LINE__, str)
#define TRACE_EW(str) TRACE_MEW(__WFILE__, __LINE__, str)

// fatal-error-trace (CRASHING TRACE), manually specified position in the file;
// we stop the program in the debugger for easy debugging of the problem that just occurred,
// the release build crashes and the problem should be clear from the call stack in the bug report;
// we do not use DebugBreak(), because in a crash it is not possible to trace where
// the DebugBreak() call is, because the exception address is somewhere in ntdll.dll
// and the Stack Back Trace section in the bug report may contain nonsense if the
// function that calls TRACE_C/MC does not use the old simple model of saving
// and working with EBP/ESP (this depends on the compiler and optimization settings), so
// for now we use the old primitive crash method by writing to NULL
#define TRACE_MC(file, line, str) \
    ((GetTrace().CriticalSection.Enter(), GetTrace().OStream() << str, \
      GetTrace()) \
         .SetInfo(file, line) \
         .SendMessageToServer(FALSE, FALSE, TRUE), \
     *((int*)NULL) = 0x666)

#define TRACE_MCW(file, line, str) \
    ((GetTrace().CriticalSection.Enter(), GetTrace().OStreamW() << str, \
      GetTrace()) \
         .SetInfoW(file, line) \
         .SendMessageToServer(FALSE, TRUE, TRUE), \
     *((int*)NULL) = 0x666)

// fatal-error-trace (CRASHING TRACE)
#define TRACE_C(str) TRACE_MC(__FILE__, __LINE__, str)
#define TRACE_CW(str) TRACE_MCW(__WFILE__, __LINE__, str)

#define ConnectToTraceServer() SalamanderDebug->TraceConnectToServer()

#define SetTraceThreadName(name) SalamanderDebug->TraceSetThreadName(name)
#define SetTraceThreadNameW(name) SalamanderDebug->TraceSetThreadName(name)

class C__Trace
{
public:
    CSalLock CriticalSection;

protected:
    const char* File;                    // helper variables for passing file name (ANSI)
    const WCHAR* FileW;                  // helper variables for passing file name (unicode)
    int Line;                            // and line number where TRACE_X() is called from
    C__StringStreamBuf TraceStringBuf;   // string buffer holding trace stream data (ANSI)
    C__StringStreamBufW TraceStringBufW; // string buffer holding trace stream data (unicode)
    C__TraceStream TraceStrStream;       // trace stream itself (ANSI)
    C__TraceStreamW TraceStrStreamW;     // trace stream itself (unicode)

public:
    C__Trace();
    ~C__Trace();

    C__Trace& SetInfo(const char* file, int line);
    C__Trace& SetInfoW(const WCHAR* file, int line);

    C__TraceStream& OStream() { return TraceStrStream; }
    C__TraceStreamW& OStreamW() { return TraceStrStreamW; }
    void SendMessageToServer(BOOL information, BOOL unicode = FALSE, BOOL crash = FALSE);
};

// Function-local static (Meyer's singleton) - same rationale as common/trace.h's
// GetTrace(). Independent per plugin DLL, each of which links this shared source separately.
C__Trace& GetTrace();

// True until ~C__Trace() runs - see common/trace.h's IsTraceAlive() for the full
// rationale (a real, observed crash: C__Handles::~C__Handles() called TRACE_I() after GetTrace()
// was already destroyed, entering an already-DeleteCriticalSection'd CRITICAL_SECTION). Function-
// local statics have no guaranteed relative destruction order beyond reverse-of-construction,
// which here is whatever each plugin's own runtime behavior happened to trigger first.
bool IsTraceAlive();

#endif // TRACE_ENABLE

//
// ****************************************************************************
// CALL-STACK
//

#ifndef CALLSTK_DISABLE

class CCallStackMessage
{
#if (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
protected:
    CCallStackMsgContext CallStkMsgContext;
#endif // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)

public:
#if (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
    // 'doNotMeasureTimes'==TRUE = do not measure Push for this call-stack macro (it likely slows things down,
    // but we do not want to remove it, it is too important for debugging)
#ifdef __BORLANDC__
    CCallStackMessage(BOOL doNotMeasureTimes, const char* format, ...)
#else  // __BORLANDC__
    CCallStackMessage(BOOL doNotMeasureTimes, int dummy, const char* format, ...)
#endif // __BORLANDC__
#else  // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
    CCallStackMessage(const char* format, ...)
#endif // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
    {
        va_list args;
        va_start(args, format);
        const std::wstring formatW = sally::debug::WidenNarrowPrintfFormat(format);
#if (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
        SalamanderDebug->Push(format != NULL ? formatW.c_str() : NULL, args, &CallStkMsgContext, doNotMeasureTimes);
#else  // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
        SalamanderDebug->Push(format != NULL ? formatW.c_str() : NULL, args, NULL, TRUE);
#endif // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
        va_end(args);
    }

    ~CCallStackMessage()
    {
#if (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
        SalamanderDebug->Pop(&CallStkMsgContext);
#else  // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
        SalamanderDebug->Pop(NULL);
#endif // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)
    }
};

#define CALLSTK_TOKEN(x, y) x##y
#define CALLSTK_TOKEN2(x, y) CALLSTK_TOKEN(x, y)
#ifdef __BORLANDC__
#define CALLSTK_UNIQUE(varname) CALLSTK_TOKEN2(varname, __LINE__) // __COUNTER__ is MSVC only
#else                                                             // __BORLANDC__
#define CALLSTK_UNIQUE(varname) CALLSTK_TOKEN2(varname, __COUNTER__)
#endif // __BORLANDC__

#if (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)

#ifndef __BORLANDC__

extern BOOL __CallStk_T; // always TRUE - just to check format string and type of parameters of call-stack macros

#define CALL_STACK_MESSAGE1(p1) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, 0, p1)
#define CALL_STACK_MESSAGE2(p1, p2) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2)), p1, p2)
#define CALL_STACK_MESSAGE3(p1, p2, p3) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3)), p1, p2, p3)
#define CALL_STACK_MESSAGE4(p1, p2, p3, p4) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4)), p1, p2, p3, p4)
#define CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5)), p1, p2, p3, p4, p5)
#define CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6)), p1, p2, p3, p4, p5, p6)
#define CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7)), p1, p2, p3, p4, p5, p6, p7)
#define CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8)), p1, p2, p3, p4, p5, p6, p7, p8)
#define CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9)), p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#define SLOW_CALL_STACK_MESSAGE1(p1) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, 0, p1)
#define SLOW_CALL_STACK_MESSAGE2(p1, p2) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2)), p1, p2)
#define SLOW_CALL_STACK_MESSAGE3(p1, p2, p3) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3)), p1, p2, p3)
#define SLOW_CALL_STACK_MESSAGE4(p1, p2, p3, p4) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4)), p1, p2, p3, p4)
#define SLOW_CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5)), p1, p2, p3, p4, p5)
#define SLOW_CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6)), p1, p2, p3, p4, p5, p6)
#define SLOW_CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7)), p1, p2, p3, p4, p5, p6, p7)
#define SLOW_CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8)), p1, p2, p3, p4, p5, p6, p7, p8)
#define SLOW_CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9)), p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define SLOW_CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define SLOW_CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define SLOW_CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define SLOW_CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define SLOW_CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define SLOW_CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define SLOW_CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define SLOW_CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define SLOW_CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define SLOW_CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define SLOW_CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define SLOW_CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, (__CallStk_T ? 0 : printf(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)), p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#else // __BORLANDC__

#define CALL_STACK_MESSAGE1(p1) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1)
#define CALL_STACK_MESSAGE2(p1, p2) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2)
#define CALL_STACK_MESSAGE3(p1, p2, p3) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3)
#define CALL_STACK_MESSAGE4(p1, p2, p3, p4) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4)
#define CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5)
#define CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6)
#define CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7)
#define CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8)
#define CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21) CCallStackMessage CALLSTK_UNIQUE(_m)(FALSE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#define SLOW_CALL_STACK_MESSAGE1(p1) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1)
#define SLOW_CALL_STACK_MESSAGE2(p1, p2) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2)
#define SLOW_CALL_STACK_MESSAGE3(p1, p2, p3) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3)
#define SLOW_CALL_STACK_MESSAGE4(p1, p2, p3, p4) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4)
#define SLOW_CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5)
#define SLOW_CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6)
#define SLOW_CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7)
#define SLOW_CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8)
#define SLOW_CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define SLOW_CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define SLOW_CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define SLOW_CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define SLOW_CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define SLOW_CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define SLOW_CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define SLOW_CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define SLOW_CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define SLOW_CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define SLOW_CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define SLOW_CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define SLOW_CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21) CCallStackMessage CALLSTK_UNIQUE(_m)(TRUE, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#endif // __BORLANDC__

#else // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)

#define CALL_STACK_MESSAGE1(p1) CCallStackMessage CALLSTK_UNIQUE(_m)(p1)
#define CALL_STACK_MESSAGE2(p1, p2) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2)
#define CALL_STACK_MESSAGE3(p1, p2, p3) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3)
#define CALL_STACK_MESSAGE4(p1, p2, p3, p4) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4)
#define CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5)
#define CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6)
#define CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7)
#define CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8)
#define CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21) CCallStackMessage CALLSTK_UNIQUE(_m)(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#define SLOW_CALL_STACK_MESSAGE1 CALL_STACK_MESSAGE1
#define SLOW_CALL_STACK_MESSAGE2 CALL_STACK_MESSAGE2
#define SLOW_CALL_STACK_MESSAGE3 CALL_STACK_MESSAGE3
#define SLOW_CALL_STACK_MESSAGE4 CALL_STACK_MESSAGE4
#define SLOW_CALL_STACK_MESSAGE5 CALL_STACK_MESSAGE5
#define SLOW_CALL_STACK_MESSAGE6 CALL_STACK_MESSAGE6
#define SLOW_CALL_STACK_MESSAGE7 CALL_STACK_MESSAGE7
#define SLOW_CALL_STACK_MESSAGE8 CALL_STACK_MESSAGE8
#define SLOW_CALL_STACK_MESSAGE9 CALL_STACK_MESSAGE9
#define SLOW_CALL_STACK_MESSAGE10 CALL_STACK_MESSAGE10
#define SLOW_CALL_STACK_MESSAGE11 CALL_STACK_MESSAGE11
#define SLOW_CALL_STACK_MESSAGE12 CALL_STACK_MESSAGE12
#define SLOW_CALL_STACK_MESSAGE13 CALL_STACK_MESSAGE13
#define SLOW_CALL_STACK_MESSAGE14 CALL_STACK_MESSAGE14
#define SLOW_CALL_STACK_MESSAGE15 CALL_STACK_MESSAGE15
#define SLOW_CALL_STACK_MESSAGE16 CALL_STACK_MESSAGE16
#define SLOW_CALL_STACK_MESSAGE17 CALL_STACK_MESSAGE17
#define SLOW_CALL_STACK_MESSAGE18 CALL_STACK_MESSAGE18
#define SLOW_CALL_STACK_MESSAGE19 CALL_STACK_MESSAGE19
#define SLOW_CALL_STACK_MESSAGE20 CALL_STACK_MESSAGE20
#define SLOW_CALL_STACK_MESSAGE21 CALL_STACK_MESSAGE21

#endif // (defined(_DEBUG) || defined(CALLSTK_MEASURETIMES)) && !defined(CALLSTK_DISABLEMEASURETIMES)

#else // CALLSTK_DISABLE

#define CALL_STACK_MESSAGE1(p1)
#define CALL_STACK_MESSAGE2(p1, p2)
#define CALL_STACK_MESSAGE3(p1, p2, p3)
#define CALL_STACK_MESSAGE4(p1, p2, p3, p4)
#define CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5)
#define CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6)
#define CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7)
#define CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8)
#define CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#define SLOW_CALL_STACK_MESSAGE1 CALL_STACK_MESSAGE1
#define SLOW_CALL_STACK_MESSAGE2 CALL_STACK_MESSAGE2
#define SLOW_CALL_STACK_MESSAGE3 CALL_STACK_MESSAGE3
#define SLOW_CALL_STACK_MESSAGE4 CALL_STACK_MESSAGE4
#define SLOW_CALL_STACK_MESSAGE5 CALL_STACK_MESSAGE5
#define SLOW_CALL_STACK_MESSAGE6 CALL_STACK_MESSAGE6
#define SLOW_CALL_STACK_MESSAGE7 CALL_STACK_MESSAGE7
#define SLOW_CALL_STACK_MESSAGE8 CALL_STACK_MESSAGE8
#define SLOW_CALL_STACK_MESSAGE9 CALL_STACK_MESSAGE9
#define SLOW_CALL_STACK_MESSAGE10 CALL_STACK_MESSAGE10
#define SLOW_CALL_STACK_MESSAGE11 CALL_STACK_MESSAGE11
#define SLOW_CALL_STACK_MESSAGE12 CALL_STACK_MESSAGE12
#define SLOW_CALL_STACK_MESSAGE13 CALL_STACK_MESSAGE13
#define SLOW_CALL_STACK_MESSAGE14 CALL_STACK_MESSAGE14
#define SLOW_CALL_STACK_MESSAGE15 CALL_STACK_MESSAGE15
#define SLOW_CALL_STACK_MESSAGE16 CALL_STACK_MESSAGE16
#define SLOW_CALL_STACK_MESSAGE17 CALL_STACK_MESSAGE17
#define SLOW_CALL_STACK_MESSAGE18 CALL_STACK_MESSAGE18
#define SLOW_CALL_STACK_MESSAGE19 CALL_STACK_MESSAGE19
#define SLOW_CALL_STACK_MESSAGE20 CALL_STACK_MESSAGE20
#define SLOW_CALL_STACK_MESSAGE21 CALL_STACK_MESSAGE21

#endif // CALLSTK_DISABLE

#ifdef _DEBUG

#define DEBUG_SLOW_CALL_STACK_MESSAGE1 SLOW_CALL_STACK_MESSAGE1
#define DEBUG_SLOW_CALL_STACK_MESSAGE2 SLOW_CALL_STACK_MESSAGE2
#define DEBUG_SLOW_CALL_STACK_MESSAGE3 SLOW_CALL_STACK_MESSAGE3
#define DEBUG_SLOW_CALL_STACK_MESSAGE4 SLOW_CALL_STACK_MESSAGE4
#define DEBUG_SLOW_CALL_STACK_MESSAGE5 SLOW_CALL_STACK_MESSAGE5
#define DEBUG_SLOW_CALL_STACK_MESSAGE6 SLOW_CALL_STACK_MESSAGE6
#define DEBUG_SLOW_CALL_STACK_MESSAGE7 SLOW_CALL_STACK_MESSAGE7
#define DEBUG_SLOW_CALL_STACK_MESSAGE8 SLOW_CALL_STACK_MESSAGE8
#define DEBUG_SLOW_CALL_STACK_MESSAGE9 SLOW_CALL_STACK_MESSAGE9
#define DEBUG_SLOW_CALL_STACK_MESSAGE10 SLOW_CALL_STACK_MESSAGE10
#define DEBUG_SLOW_CALL_STACK_MESSAGE11 SLOW_CALL_STACK_MESSAGE11
#define DEBUG_SLOW_CALL_STACK_MESSAGE12 SLOW_CALL_STACK_MESSAGE12
#define DEBUG_SLOW_CALL_STACK_MESSAGE13 SLOW_CALL_STACK_MESSAGE13
#define DEBUG_SLOW_CALL_STACK_MESSAGE14 SLOW_CALL_STACK_MESSAGE14
#define DEBUG_SLOW_CALL_STACK_MESSAGE15 SLOW_CALL_STACK_MESSAGE15
#define DEBUG_SLOW_CALL_STACK_MESSAGE16 SLOW_CALL_STACK_MESSAGE16
#define DEBUG_SLOW_CALL_STACK_MESSAGE17 SLOW_CALL_STACK_MESSAGE17
#define DEBUG_SLOW_CALL_STACK_MESSAGE18 SLOW_CALL_STACK_MESSAGE18
#define DEBUG_SLOW_CALL_STACK_MESSAGE19 SLOW_CALL_STACK_MESSAGE19
#define DEBUG_SLOW_CALL_STACK_MESSAGE20 SLOW_CALL_STACK_MESSAGE20
#define DEBUG_SLOW_CALL_STACK_MESSAGE21 SLOW_CALL_STACK_MESSAGE21

#else // _DEBUG

#define DEBUG_SLOW_CALL_STACK_MESSAGE1(p1)
#define DEBUG_SLOW_CALL_STACK_MESSAGE2(p1, p2)
#define DEBUG_SLOW_CALL_STACK_MESSAGE3(p1, p2, p3)
#define DEBUG_SLOW_CALL_STACK_MESSAGE4(p1, p2, p3, p4)
#define DEBUG_SLOW_CALL_STACK_MESSAGE5(p1, p2, p3, p4, p5)
#define DEBUG_SLOW_CALL_STACK_MESSAGE6(p1, p2, p3, p4, p5, p6)
#define DEBUG_SLOW_CALL_STACK_MESSAGE7(p1, p2, p3, p4, p5, p6, p7)
#define DEBUG_SLOW_CALL_STACK_MESSAGE8(p1, p2, p3, p4, p5, p6, p7, p8)
#define DEBUG_SLOW_CALL_STACK_MESSAGE9(p1, p2, p3, p4, p5, p6, p7, p8, p9)
#define DEBUG_SLOW_CALL_STACK_MESSAGE10(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10)
#define DEBUG_SLOW_CALL_STACK_MESSAGE11(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11)
#define DEBUG_SLOW_CALL_STACK_MESSAGE12(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12)
#define DEBUG_SLOW_CALL_STACK_MESSAGE13(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13)
#define DEBUG_SLOW_CALL_STACK_MESSAGE14(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14)
#define DEBUG_SLOW_CALL_STACK_MESSAGE15(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15)
#define DEBUG_SLOW_CALL_STACK_MESSAGE16(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16)
#define DEBUG_SLOW_CALL_STACK_MESSAGE17(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17)
#define DEBUG_SLOW_CALL_STACK_MESSAGE18(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18)
#define DEBUG_SLOW_CALL_STACK_MESSAGE19(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19)
#define DEBUG_SLOW_CALL_STACK_MESSAGE20(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20)
#define DEBUG_SLOW_CALL_STACK_MESSAGE21(p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21)

#endif // _DEBUG

// empty macro: tells CheckStk that we do not want a call-stack message for this function
#define CALL_STACK_MESSAGE_NONE

//
// ****************************************************************************
// TraceAttachCurrentThread + SetThreadNameInVCAndTrace
//

// do not use if SalamanderDebug->TraceAttachThread was already called for this thread (directly
// or e.g. when starting a thread via CThreadQueue::StartThread)
inline void TraceAttachCurrentThread() { SalamanderDebug->TraceAttachThread(GetCurrentThread(), SalGetCurrentThreadId()); }

inline void SetThreadNameInVCAndTrace(const wchar_t* name) { SalamanderDebug->SetThreadNameInVCAndTrace(name); }
