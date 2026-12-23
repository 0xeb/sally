// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <string>

// ****************************************************************************
//
// CCompareOptions
//

struct CCompareOptions
{
    // Consider all files as text files.
    int ForceText;

    // Consider all files as binaty files.
    int ForceBinary;

    // Ignore changes in horizontal white space.
    int IgnoreSpaceChange;

    // Ignore all horizontal white space.
    int IgnoreAllSpace;

    // included in ignore-space-change processing
    // Ignore changes that affect only blank lines.
    //int IgnoreBlankLines;

    // Treat linebreaks as regular white space. Implies IgnoreSpaceChange.
    int IgnoreLineBreakChanges;

    // Options.IgnoreSpaceChange || Options.IgnoreAllSpace;
    int IgnoreSomeSpace;

    // Ignore differences in case of letters
    int IgnoreCase;

    int EolConversion[2];

    // Calculate detailed differences, makes sense only when
    // IgnoreLineBreakChanges = 0
    int DetailedDifferences;

    // Input text file encoding, used only for text file comparison
    int Encoding[2];

    // Endians for UTF-16, UTF-32 encodings, used only for text file comparison
    int Endians[2];

    // Recode text file using Salamander conversion table, used only for text
    // file comparison, with ASCII8 encoding
    int PerformASCII8InputEnc[2];

    // Name of conversion table, "" means autodetection, used only for text
    // file comparison, with ASCII8 encoding and PerformASCII8InputEnc != 0
    std::wstring ASCII8InputEncTableName[2];

    // Normalize Unicode texts to Normalization Form C using normaliz.dll
    BOOL NormalizationForm;

    bool operator==(const CCompareOptions& other) const noexcept
    {
        if ((ForceText != 0) != (other.ForceText != 0) ||
            (ForceBinary != 0) != (other.ForceBinary != 0) ||
            (IgnoreSpaceChange != 0) != (other.IgnoreSpaceChange != 0) ||
            (IgnoreAllSpace != 0) != (other.IgnoreAllSpace != 0) ||
            (IgnoreLineBreakChanges != 0) != (other.IgnoreLineBreakChanges != 0) ||
            (IgnoreCase != 0) != (other.IgnoreCase != 0) ||
            (DetailedDifferences != 0) != (other.DetailedDifferences != 0) ||
            (NormalizationForm != 0) != (other.NormalizationForm != 0))
            return false;
        for (int file = 0; file < 2; ++file)
        {
            if (EolConversion[file] != other.EolConversion[file] ||
                Encoding[file] != other.Encoding[file] ||
                Endians[file] != other.Endians[file] ||
                (PerformASCII8InputEnc[file] != 0) != (other.PerformASCII8InputEnc[file] != 0) ||
                ASCII8InputEncTableName[file] != other.ASCII8InputEncTableName[file])
                return false;
        }
        // IgnoreSomeSpace is derived by the worker, not independently saved intent.
        return true;
    }
};

extern CCompareOptions DefaultCompareOptions;

// ****************************************************************************
//
// CEditScript
//

struct CChange
{
    union
    {
        struct
        {
            size_t Deleted;   // Length of subsequence deleted from the first sequence.
            size_t Inserted;  // Length of subsequence inserted to the seccond sequence.
            size_t DeletePos; // Position in the first sequence.
            size_t InsertPos; // Position in the seccond sequence.
        };
        struct
        {
            size_t Length[2];
            size_t Position[2];
        };
    };

    CChange(size_t deleted, size_t inserted, size_t deletePos, size_t insertPos) : Deleted(deleted), Inserted(inserted), DeletePos(deletePos),
                                                                                   InsertPos(insertPos) {}
};

typedef std::vector<CChange> CEditScript;

// ****************************************************************************
//
// CBinaryChanges
//

enum
{
    MaxBinChanges = 32 * 1024
};

struct CBinaryChange
{
    QWORD Offset;
    QWORD Length;

    CBinaryChange(QWORD offset, QWORD length)
    {
        Offset = offset;
        Length = length;
    }
};

typedef std::vector<CBinaryChange> CBinaryChanges;

// ****************************************************************************
//
// CLineScript
//

class CLineSpec
{
public:
    // line class
    enum
    {
        lcCommon = 0,
        lcChange = 1,
        lcSeparator = 2,
        lcBlank = 3,
    };

    CLineSpec(int lineClass, int line = 0) : Line(line << LineShift | lineClass & ClassMask), Changes(NULL) {}
    CLineSpec(int lineClass, int line, const std::vector<int>& changes);
    CLineSpec(int lineClass, int line, int begin, int end);
    void DeleteData()
    {
        if (Changes)
            delete[] Changes; // new int[]
    }

    int GetLine() const { return Line >> LineShift; }
    int GetClass() const { return int(Line & ClassMask); }
    int* GetChanges() const { return Changes; }

    static int MaxLines() { return ~int(0) >> LineShift; }
    bool IsBlank() const { return GetClass() >= lcSeparator; }

protected:
    enum
    {
        LineShift = 2,
        ClassMask = 3
    };
    int Line;
    int* Changes;
};

//typedef std::vector<CLineSpec> CLineScript;
class CLineScript : public std::vector<CLineSpec>
{
    SUPER(std::vector<CLineSpec>);

public:
    typedef super::value_type value_type;
    CLineScript() : Owner(true) {}
    ~CLineScript() { clear(); }
    void swap(CLineScript& v);
    void clear();
    void release() { Owner = false; }

protected:
    bool Owner;
    // those should be never called, for paranoid people there should be also
    // non-cost variants of (r)begin,(r)end and operator[]
    void resize(size_type, value_type) {}
    void resize(size_type) {}
    void pop_back() {}
    iterator erase(iterator pos) { return pos; }
    iterator erase(iterator first, iterator last) { return first; }
};

// ****************************************************************************
//
// CBinaryCompareResults
//

struct CBinaryCompareResults
{
    struct
    {
        const wchar_t* Name;
        QWORD Size;
    } Files[2];
    CCompareOptions& Options;
    QWORD FirstChange;

    CBinaryCompareResults(CCompareOptions& options) : Options(options) {}
};

// ****************************************************************************
//
// Often used types
//

typedef std::vector<int> CIntIndexes; // integer indexes
typedef std::vector<size_t> CIndexes; // positive indexes

// ****************************************************************************
//
// CTextCompareResults
//

template <class CChar>
struct CTextCompareResults
{
    typedef std::vector<CChar*> CLineBuffer;
    struct CFiles
    {
        const wchar_t* Name;
        CChar* Text;
        CLineBuffer Lines;
        CLineScript LineScript;
        std::wstring Encoding;
    } Files[2];
    CCompareOptions& Options;
    CIntIndexes ChangesToLines;
    CIntIndexes ChangesLengths;
    CEditScript Changes; // data to fill combo-box

    CTextCompareResults(CCompareOptions& options) : Options(options) {}
};

// ****************************************************************************
//
// CEditScriptBuilder -- builds an edit script
//

class CEditScriptBuilder
{
public:
    CEditScriptBuilder(CEditScript& editScript)
        : EditScript(editScript), DeletePos(0), InsertPos(0) {}

    void operator()(char op, size_t off, size_t len);

protected:
    size_t DeletePos;
    size_t InsertPos;
    CEditScript& EditScript;
};

// ****************************************************************************
//
// CWorkerFileData
//

struct CWorkerFileData
{
    std::wstring Name;
    HANDLE File;
    QWORD Size;

    CWorkerFileData();
    ~CWorkerFileData();
    HANDLE DetachHFile();
};

// ****************************************************************************
//
// CFilecompWorker
//

template <class CChar>
class CFilecompCoWorkerOptimized; // cwoptim.h, after this header

class CFilecompWorker : public CThread
{
public:
    // Generic failure. The message remains UTF-16 from the worker through the
    // synchronous WN_ERROR handoff to the UI thread.
    class CException : public std::exception
    {
        std::wstring Message;

    public:
        CException(const wchar_t* s = L"Unspecified Error.") : Message(s != NULL ? s : L"") {}
        const wchar_t* WhatW() const { return Message.c_str(); }
        static void Raise(int error, int lastError, ...);
    };
    // aborted by the user
    class CAbortByUserException : public std::exception
    {
    public:
        CAbortByUserException() {}
    };
    // files are identical
    class CFilesDontDifferException : public std::exception
    {
    public:
        CFilesDontDifferException() {}
    };
    // files are identical
    class CAllDiffsIgnoredException : public std::exception
    {
    public:
        CAllDiffsIgnoredException() {}
    };

    CFilecompWorker(HWND parent, HWND mainWindow, const wchar_t* name0,
                    const wchar_t* name1, const CCompareOptions& options,
                    const int& cancelFlag, HANDLE event);

protected:
    HWND Parent;
    HWND MainWindow; // The window receiving WM_USER_WORKERNOTIFIES
    CCompareOptions Options;
    const int& CancelFlag; // 0 ... keep going, any other value terminates the worker
    HANDLE Event;

    CWorkerFileData Files[2];

    virtual unsigned Body();
    void GuardedBody();
    void CompareBinaryFiles();
    int CompareBinaryFilesAux(CCachedFile (&cf)[2], QWORD& changeOffs);
    int FindDifferencesBody(CCachedFile (&cf)[2], QWORD changeOffs, CBinaryChanges& changes);

    template <class CChar>
    void CompareTextFiles(CTextFileReader (&reader)[2])
    {
        CFilecompCoWorkerOptimized<CChar>(MainWindow, Options, CancelFlag).Compare(reader);
    }
};
