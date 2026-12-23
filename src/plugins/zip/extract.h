// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

/*
int MatchFiles(CDynamicArray *namesArray, CExtractInfo *info);
int FindFile(const char *name, CFileInfo * fileInfo, CExtractInfo *info);
int PrepareMaskArray(CDynamicArray * maskArray, const char * masks, 
                     CExtractInfo * info);
int MatchFilesToMask(CDynamicArray * maskArray, CExtractInfo * info);
void InflateFreeFixedHufman(CExtractInfo *info);
int ExtractFiles(const char *targetDir, CExtractInfo *info);
int ExtractSingleFile(char * targetDir, int targetDirLen,
                      CFileInfo * fileInfo, CExtractInfo * info);
*/
class CZipUnpack : public CZipCommon
{
public:
    TIndirectArray2<CFileInfo>* ExtrFiles; //files to be extracted
    int DialogFlags;
    bool SkipAllIOErrors;
    bool SkipAllLongNames;
    bool SkipAllEncrypted;
    bool SkipAllDataErr;
    bool SkipAllBadMathods;
    DWORD Silent;
    std::wstring FileNameDisp; //file name displayed on the screen
    HANDLE Heap;        //on this heap is allocated memory in inflate.cpp
    char* InputBuffer;
    unsigned InBufSize;
    char* SlideWindow;
    unsigned WinSize;
    //unsigned                InputPos;       //read position in zip file
    QWORD BytesLeft;   //number of copressed bytes remainig
                       //to read from zipfile
    CFile* OutputFile; //current output file
    int OutputError;
    __UINT32 Crc;
    __UINT32 Keys[3]; //decryption keys
    std::vector<std::string> Passwords; // encoded ZIP passwords, owned for this extraction
    bool Encrypted;
    bool AllocateWholeFile;
    bool TestAllocateWholeFile;

    //inflate specifics
    //fixed hufman trees
    void* fixed_tl64; // !! must be NULL initialized
    void* fixed_td64; //before calling inflate
    int fixed_bl64,
        fixed_bd64;
    void* fixed_tl32; // !! must be NULL initialized
    void* fixed_td32; //before calling inflate
    int fixed_bl32,
        fixed_bd32;

    //file testing
    bool Test;
    BOOL AllFilesOK;
    QWORD ExtractedBytes; //number of bytes 'extracted' from file. Used for testing

    //unshrink
    char* OutputBuffer;
    unsigned OutBufSize;
    bool Unshrinking;

    CZipUnpack(const wchar_t* zipName, const char* zipRoot, CSalamanderForOperationsAbstract* salamander,
               std::vector<std::wstring>* archiveVolumes);

    ~CZipUnpack()
    {
        if (OutputBuffer)
            free(OutputBuffer);
        if (Heap)
            HeapDestroy(Heap);
    }

    int UnpackArchive(const wchar_t* targetDir, SalEnumSelection next, void* param);
    int UnpackOneFile(const char* nameInZip, const CFileData* fileData, const wchar_t* targetPath, const wchar_t* newFileName);
    int UnpackWholeArchive(const char* mask, const wchar_t* targetDir);

    //int EnumFiles(CDynamicArray * namesArray, SalEnumSelection next, void * param);
    //int MatchFiles(CDynamicArray *namesArray);
    int FindFile(const char* name, CFileInfo* fileInfo, int nItem);
    int PrepareMaskArray(TIndirectArray2<std::string>& maskArray, const char* masks);
    int MatchFilesToMask(TIndirectArray2<std::string>& maskArray);
    int InflateFile(CFileInfo* fileInfo, BOOL deflate64, int* errorID);
    void InflateFreeFixedHufman();
    int UnStoreFile(CFileInfo* fileInfo, int* errorID);
    int ExplodeFile(CFileInfo* fileInfo, int* errorID);
    int UnShrinkFile(CFileInfo* fileInfo, int* errorID);
    int UnReduceFile(CFileInfo* fileInfo, int* errorID);
    int UnBZIP2File(CFileInfo* fileInfo, int* errorID);
    int ExtractFiles(const wchar_t* targetDir);
    int ExtractSingleFile(const wchar_t* targetDir, CFileInfo* fileInfo, BOOL* success,
                          const wchar_t* newFileName = NULL);
    int SafeRead(void* buffer, unsigned bytesToRead, bool* skipAll);
    // int SafeRead(void * buffer, unsigned bytesToRead,
    //              unsigned * bytesRead, bool * skipAll);
    int SafeCreateCFile(CFile** file, const wchar_t* fileName, const wchar_t* arcName,
                        const wchar_t* fileData, unsigned int access, unsigned int share,
                        unsigned int attributes, int flags, DWORD* silent,
                        bool* skipAll, QWORD size);
    void QuickSortHeaders2(int left, int right, TIndirectArray2<CFileInfo>& headers);
    BOOL ProgressAddSize(QWORD size);
};
