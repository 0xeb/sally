// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A thumbnail made from a plugin's rows (CSalamanderThumbnailMaker's work, UI-free): the picture's size
// and flags (SetParameters), its rows of 32-bit pixels (GetBuffer, ProcessBuffer: top-down, or bottom-up
// when mirrored vertically), shrunk to fit the thumbnail's square keeping the proportions (ThumbnailShrink:
// each new pixel the weighted average of the pixels it covers), then mirrored or turned as the flags ask.
// Native's icon reader and the Qt frontends share it; each makes its own bitmap from the result. A pixel is
// a DWORD as a 32-bit DIB lays it out; the shrink treats its three low bytes alike.

#include <cstdint>
#include <algorithm>
#include <cstring>
#include <vector>

// spl_thum.h's flags
constexpr std::uint32_t ThumbnailMirrorHor = 1;   // SSTHUMB_MIRROR_HOR
constexpr std::uint32_t ThumbnailMirrorVert = 2;  // SSTHUMB_MIRROR_VERT
constexpr std::uint32_t ThumbnailRotate90CW = 4;  // SSTHUMB_ROTATE_90CW
constexpr std::uint32_t ThumbnailOnlyPreview = 8; // SSTHUMB_ONLY_PREVIEW

// CShrinkImage: the rows shrunk as they come
class ThumbnailShrink
{
public:
    // Alloc: false when a size is 0
    bool Alloc(std::uint32_t origWidth, std::uint32_t origHeight, std::uint16_t newWidth, std::uint16_t newHeight,
               std::uint32_t* outBuff, bool processTopDown)
    {
        Destroy();
        if (origWidth == 0 || origHeight == 0 || newWidth == 0 || newHeight == 0)
            return false;
        // the coefficients, a cleared buffer
        rowCoeff_ = CreateCoeff(origWidth, newWidth, normCoeffX_);
        colCoeff_ = CreateCoeff(origHeight, newHeight, normCoeffY_);
        buff_.assign(3 * static_cast<size_t>(newWidth), 0);
        origHeight_ = origHeight;
        newWidth_ = newWidth;
        processTopDown_ = processTopDown;
        yCoeff_ = colCoeff_.data();
        normCoeff_ = normCoeffY_ * normCoeffX_; // the centre's and the right pixel's for a next round
        yBndr_ = *yCoeff_++;                    // the section's last row
        yCoeff_++;                              // the first row's coefficient skipped
        // from the bottom: the last row first
        outLine_ = processTopDown_ ? outBuff : outBuff + static_cast<size_t>(newWidth) * (newHeight - 1);
        return true;
    }

    void Destroy()
    {
        rowCoeff_.clear();
        colCoeff_.clear();
        buff_.clear();
        normCoeffX_ = normCoeffY_ = normCoeff_ = 0;
        yCoeff_ = nullptr;
        y_ = yBndr_ = 0;
        outLine_ = nullptr;
        origHeight_ = 0;
        newWidth_ = 0;
        processTopDown_ = true;
    }

    void ProcessRows(const std::uint32_t* inBuff, std::uint32_t rowCount)
    {
        auto c0 = [](std::uint32_t rgb) { return rgb & 0xFF; };
        auto c1 = [](std::uint32_t rgb) { return (rgb >> 8) & 0xFF; };
        auto c2 = [](std::uint32_t rgb) { return (rgb >> 16) & 0xFF; };
        auto out = [](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
            return (a & 0xFF) | ((b & 0xFF) << 8) | ((c & 0xFF) << 16);
        };
        std::uint32_t* currPix;
        const std::uint32_t* ptrXCoeff;
        std::uint32_t xCoeff, yCoeff, xNewCoeff, x1, x2, xBndr, r, g, b, rgb;
        for (std::uint32_t y = y_; y < y_ + rowCount; y++)
        {
            currPix = buff_.data();
            ptrXCoeff = rowCoeff_.data();
            xBndr = *ptrXCoeff++; // the largest x
            ptrXCoeff++;          // the row's first left coefficient is the centre's
            xCoeff = *ptrXCoeff++; // the right one
            x2 = 0;
            if (y == yBndr_)
            {
                // the section's last row: its coefficient, and the next section's first row's
                const std::uint32_t yLastCoeff = *yCoeff_++;
                if (y + 1 < origHeight_)
                {
                    yBndr_ = *yCoeff_++;
                    yCoeff = *yCoeff_++;
                }
                else
                {
                    yBndr_ = 0;
                    yCoeff = 0;
                }
                xNewCoeff = yCoeff * xCoeff;
                xCoeff *= yLastCoeff;
                const std::uint32_t midNewCoeff = yCoeff * normCoeffX_;
                const std::uint32_t midCoeff = yLastCoeff * normCoeffX_;
                std::uint32_t nextR = 0, nextG = 0, nextB = 0; // the next row's pixel
                for (x1 = 0; x1 + 1 < newWidth_; x1++)
                {
                    for (; x2 < xBndr; x2++)
                    {
                        rgb = *inBuff++;
                        r = c0(rgb), g = c1(rgb), b = c2(rgb);
                        currPix[0] += midCoeff * r;
                        currPix[1] += midCoeff * g;
                        currPix[2] += midCoeff * b;
                        nextR += midNewCoeff * r;
                        nextG += midNewCoeff * g;
                        nextB += midNewCoeff * b;
                    }
                    rgb = *inBuff++; // the rightmost pixel
                    r = c0(rgb), g = c1(rgb), b = c2(rgb);
                    *outLine_++ = out((currPix[0] + xCoeff * r) >> 24, (currPix[1] + xCoeff * g) >> 24,
                                      (currPix[2] + xCoeff * b) >> 24);
                    currPix[0] = nextR + xNewCoeff * r;
                    currPix[1] = nextG + xNewCoeff * g;
                    currPix[2] = nextB + xNewCoeff * b;
                    x2++;
                    currPix += 3;
                    xBndr = *ptrXCoeff++;
                    xNewCoeff = yCoeff * *ptrXCoeff;
                    xCoeff = yLastCoeff * *ptrXCoeff++;
                    currPix[0] += xCoeff * r;
                    currPix[1] += xCoeff * g;
                    currPix[2] += xCoeff * b;
                    nextR = xNewCoeff * r;
                    nextG = xNewCoeff * g;
                    nextB = xNewCoeff * b;
                    xNewCoeff = yCoeff * *ptrXCoeff;
                    xCoeff = yLastCoeff * *ptrXCoeff++;
                }
                // the last pixel: no next pixel's left part
                for (; x2 < xBndr; x2++)
                {
                    rgb = *inBuff++;
                    r = c0(rgb), g = c1(rgb), b = c2(rgb);
                    currPix[0] += midCoeff * r;
                    currPix[1] += midCoeff * g;
                    currPix[2] += midCoeff * b;
                    nextR += midNewCoeff * r;
                    nextG += midNewCoeff * g;
                    nextB += midNewCoeff * b;
                }
                rgb = *inBuff++;
                r = c0(rgb), g = c1(rgb), b = c2(rgb);
                *outLine_++ = out((currPix[0] + xCoeff * r) >> 24, (currPix[1] + xCoeff * g) >> 24,
                                  (currPix[2] + xCoeff * b) >> 24);
                currPix[0] = nextR + xNewCoeff * r;
                currPix[1] = nextG + xNewCoeff * g;
                currPix[2] = nextB + xNewCoeff * b;
                if (!processTopDown_) // from the bottom: a row up
                    outLine_ -= static_cast<size_t>(newWidth_) * 2;
            }
            else
            {
                xCoeff *= normCoeffY_;
                for (x1 = 0; x1 + 1 < newWidth_; x1++)
                {
                    for (; x2 < xBndr; x2++)
                    {
                        rgb = *inBuff++;
                        r = c0(rgb), g = c1(rgb), b = c2(rgb);
                        currPix[0] += normCoeff_ * r;
                        currPix[1] += normCoeff_ * g;
                        currPix[2] += normCoeff_ * b;
                    }
                    rgb = *inBuff++;
                    r = c0(rgb), g = c1(rgb), b = c2(rgb);
                    currPix[0] += xCoeff * r;
                    currPix[1] += xCoeff * g;
                    currPix[2] += xCoeff * b;
                    x2++;
                    currPix += 3;
                    xBndr = *ptrXCoeff++;
                    xCoeff = normCoeffY_ * *ptrXCoeff++;
                    currPix[0] += xCoeff * r;
                    currPix[1] += xCoeff * g;
                    currPix[2] += xCoeff * b;
                    xCoeff = normCoeffY_ * *ptrXCoeff++;
                }
                for (; x2 < xBndr; x2++)
                {
                    rgb = *inBuff++;
                    r = c0(rgb), g = c1(rgb), b = c2(rgb);
                    currPix[0] += normCoeff_ * r;
                    currPix[1] += normCoeff_ * g;
                    currPix[2] += normCoeff_ * b;
                }
                rgb = *inBuff++;
                r = c0(rgb), g = c1(rgb), b = c2(rgb);
                currPix[0] += xCoeff * r;
                currPix[1] += xCoeff * g;
                currPix[2] += xCoeff * b;
            }
        }
        y_ += rowCount;
    }

private:
    // CreateCoeff: per new pixel the last old pixel it covers, the left one's and the right one's weights
    static std::vector<std::uint32_t> CreateCoeff(std::uint32_t origLen, std::uint16_t newLen, std::uint32_t& norm)
    {
        std::vector<std::uint32_t> res(3 * static_cast<size_t>(newLen));
        std::uint32_t* coeff = res.data();
        std::uint32_t sum = 0, lCoeff, rCoeff = 0, boundary, modulo;
        norm = (static_cast<std::uint32_t>(newLen) << 12) / origLen;
        for (std::uint32_t i = 0; i < newLen; i++)
        {
            sum += origLen;
            boundary = sum / newLen; // the pixel the new boundary crosses
            lCoeff = norm - rCoeff;
            modulo = sum % newLen;
            if (modulo == 0)
            {
                boundary--; // between two pixels: the left one
                rCoeff = norm;
            }
            else
                rCoeff = (modulo << 12) / origLen;
            *coeff++ = boundary;
            *coeff++ = lCoeff;
            *coeff++ = rCoeff;
        }
        return res;
    }

    std::uint32_t normCoeffX_ = 0, normCoeffY_ = 0, normCoeff_ = 0;
    std::vector<std::uint32_t> rowCoeff_, colCoeff_, buff_;
    const std::uint32_t* yCoeff_ = nullptr;
    std::uint32_t y_ = 0, yBndr_ = 0;
    std::uint32_t* outLine_ = nullptr;
    std::uint32_t origHeight_ = 0;
    std::uint16_t newWidth_ = 0;
    bool processTopDown_ = true;
};

// CSalamanderThumbnailMaker's state and its interface's work; 'cancelled' is the reader's stop (ICStopWork)
class ThumbnailMakerCore
{
public:
    // Clear: before the next thumbnail ('maxSize' the square's side; -1 keeps it)
    void Clear(int maxSize = -1)
    {
        error_ = false;
        nextLine_ = -1;
        originalWidth_ = originalHeight_ = 0;
        flags_ = 0;
        processTopDown_ = true;
        realWidth_ = realHeight_ = 0;
        if (maxSize != -1 && (maxSize != maxWidth_ || maxSize != maxHeight_))
        {
            thumbnail_.clear();
            aux_.clear();
            maxWidth_ = maxHeight_ = maxSize;
        }
        shrink_ = false;
        shrinker_.Destroy();
    }

    bool Ready() const { return originalHeight_ != 0 && nextLine_ >= originalHeight_ && !error_; }
    bool OnlyPreview() const { return (flags_ & ThumbnailOnlyPreview) != 0; }
    int Width() const { return realWidth_; }
    int Height() const { return realHeight_; }
    const std::uint32_t* Pixels() const { return thumbnail_.data(); } // Width() x Height(), top-down

    // TransformThumbnail: the mirror and the turn left to do (the vertical mirror is already done)
    void Transform()
    {
        const std::uint32_t t = flags_ & (ThumbnailMirrorHor | ThumbnailRotate90CW);
        const std::uint32_t w = static_cast<std::uint32_t>(realWidth_), h = static_cast<std::uint32_t>(realHeight_);
        const std::uint32_t* src = thumbnail_.data();
        std::uint32_t* dst = aux_.data();
        if (t == ThumbnailMirrorHor)
        {
            for (std::uint32_t line = 0; line < h; line++, src += w, dst += w)
                for (std::uint32_t i = 0; i < w; i++)
                    dst[w - 1 - i] = src[i];
        }
        else if (t == (ThumbnailMirrorHor | ThumbnailRotate90CW))
        {
            const std::uint32_t end = h * w - 1;
            for (std::uint32_t line = 0; line < h; line++, src += w)
            {
                std::uint32_t offset = end - line;
                for (std::uint32_t i = 0; i < w; i++, offset -= h)
                    dst[offset] = src[i];
            }
        }
        else if (t == ThumbnailRotate90CW)
        {
            for (std::uint32_t line = 0; line < h; line++, src += w)
            {
                std::uint32_t offset = h - 1 - line;
                for (std::uint32_t i = 0; i < w; i++, offset += h)
                    dst[offset] = src[i];
            }
        }
        else
            return;
        thumbnail_.swap(aux_);
        if (t & ThumbnailRotate90CW)
        {
            realWidth_ = static_cast<int>(h);
            realHeight_ = static_cast<int>(w);
        }
    }

    // HandleIncompleteImages: a picture cut short (no error, at least three thumbnail rows made) is
    // finished in white so no earlier thumbnail shows through
    void HandleIncompleteImages(bool cancelled)
    {
        if (!error_ && nextLine_ < originalHeight_ && realHeight_ > 0 && nextLine_ >= (3 * originalHeight_ / realHeight_) &&
            !cancelled && originalWidth_ > 0 && GetBuffer(1) != nullptr)
        {
            std::memset(buffer_.data(), 0xFF, buffer_.size() * sizeof(std::uint32_t));
            const int rows = static_cast<int>(buffer_.size()) / originalWidth_;
            if (rows > 0)
                while (nextLine_ < originalHeight_)
                    if (!ProcessBuffer(buffer_.data(), (std::min)(rows, originalHeight_ - nextLine_), cancelled))
                        break;
        }
    }

    bool SetParameters(int picWidth, int picHeight, std::uint32_t flags)
    {
        if (error_)
            return false;
        if (picWidth < 1 || picHeight < 1 || maxWidth_ < 1 || maxHeight_ < 1)
        {
            error_ = true;
            return false;
        }
        originalWidth_ = picWidth;
        originalHeight_ = picHeight;
        flags_ = flags;
        processTopDown_ = (flags & ThumbnailMirrorVert) == 0;
        if (originalWidth_ <= maxWidth_ && originalHeight_ <= maxHeight_)
        {
            realWidth_ = originalWidth_; // copied as it is
            realHeight_ = originalHeight_;
            shrink_ = false;
        }
        else
        {
            // the proportions kept
            if (static_cast<double>(maxWidth_) / maxHeight_ < static_cast<double>(originalWidth_) / originalHeight_)
            {
                realWidth_ = maxWidth_;
                realHeight_ = static_cast<int>(static_cast<double>(maxWidth_) /
                                               (static_cast<double>(originalWidth_) / originalHeight_));
            }
            else
            {
                realHeight_ = maxHeight_;
                realWidth_ = static_cast<int>(static_cast<double>(maxHeight_) /
                                              (static_cast<double>(originalHeight_) / originalWidth_));
            }
            if (realWidth_ < 1) // never 0: rather the proportions broken
                realWidth_ = 1;
            if (realHeight_ < 1)
                realHeight_ = 1;
            shrink_ = true;
        }
        const size_t square = static_cast<size_t>(maxWidth_) * maxHeight_;
        if (thumbnail_.size() != square)
            thumbnail_.assign(square, 0);
        if (aux_.size() != square)
            aux_.assign(square, 0);
        if (shrink_ && !shrinker_.Alloc(static_cast<std::uint32_t>(originalWidth_), static_cast<std::uint32_t>(originalHeight_),
                                        static_cast<std::uint16_t>(realWidth_), static_cast<std::uint16_t>(realHeight_),
                                        thumbnail_.data(), processTopDown_))
        {
            error_ = true;
            return false;
        }
        nextLine_ = 0;
        return true;
    }

    bool GetCancelProcessing(bool cancelled) const { return error_ || nextLine_ >= originalHeight_ || cancelled; }

    // ProcessBuffer: 'buffer' nullptr is GetBuffer's; true while rows are still expected
    bool ProcessBuffer(const void* buffer, int rowsCount, bool cancelled)
    {
        if (error_ || nextLine_ >= originalHeight_ || cancelled || nextLine_ == -1)
            return false;
        if (nextLine_ + rowsCount > originalHeight_)
        {
            error_ = true;
            return false;
        }
        if (buffer == nullptr)
        {
            if (originalWidth_ <= 0 || static_cast<int>(buffer_.size()) / originalWidth_ < rowsCount)
            {
                error_ = true;
                return false;
            }
            buffer = buffer_.data();
        }
        if (rowsCount > 0)
        {
            const std::uint32_t* rows = static_cast<const std::uint32_t*>(buffer);
            if (shrink_)
                shrinker_.ProcessRows(rows, static_cast<std::uint32_t>(rowsCount));
            else if (processTopDown_)
                std::memcpy(thumbnail_.data() + static_cast<size_t>(nextLine_) * realWidth_, rows,
                            static_cast<size_t>(rowsCount) * realWidth_ * sizeof(std::uint32_t));
            else
                for (int i = 0; i < rowsCount; i++)
                    std::memcpy(thumbnail_.data() + static_cast<size_t>(originalHeight_ - nextLine_ - i - 1) * realWidth_,
                                rows + static_cast<size_t>(i) * realWidth_, realWidth_ * sizeof(std::uint32_t));
            nextLine_ += rowsCount;
        }
        return nextLine_ < originalHeight_;
    }

    void* GetBuffer(int rowsCount)
    {
        if (error_ || rowsCount < 0 || originalWidth_ <= 0)
            return nullptr;
        const size_t required = static_cast<size_t>(rowsCount) * originalWidth_;
        if (required > buffer_.size())
            buffer_.resize(required);
        return buffer_.data();
    }

    void SetError() { error_ = true; }

private:
    std::vector<std::uint32_t> buffer_;    // the plugin's rows
    std::vector<std::uint32_t> thumbnail_; // the shrunk picture
    std::vector<std::uint32_t> aux_;       // TransformThumbnail's
    bool error_ = false;
    int nextLine_ = -1;
    int maxWidth_ = 0, maxHeight_ = 0;
    int realWidth_ = 0, realHeight_ = 0;
    int originalWidth_ = 0, originalHeight_ = 0;
    std::uint32_t flags_ = 0;
    bool processTopDown_ = true;
    bool shrink_ = false;
    ThumbnailShrink shrinker_;
};
