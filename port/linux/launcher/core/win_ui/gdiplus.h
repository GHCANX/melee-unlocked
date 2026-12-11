// GDI+ for the Linux launcher core: only so port/app/launcher_yglobby.cpp compiles (see win_ui.h). Nothing here draws;
// Bitmap::FromStream answers null, so the lobby's own round avatars are not made on Linux (the Qt page loads them).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win_ui.h"
#include <utility>

#define PixelFormat32bppPARGB 0xE200B
namespace Gdiplus {
typedef float REAL;
typedef DWORD ARGB;
enum Status { Ok = 0, GenericError = 1 };
enum SmoothingMode { SmoothingModeAntiAlias = 4 };
enum PixelOffsetMode { PixelOffsetModeHalf = 4 };
enum InterpolationMode { InterpolationModeHighQualityBicubic = 7 };
enum Unit { UnitPixel = 2 };
enum WrapMode { WrapModeTile = 0 };
enum MatrixOrder { MatrixOrderPrepend = 0, MatrixOrderAppend = 1 };
enum TextRenderingHint { TextRenderingHintAntiAliasGridFit = 3, TextRenderingHintClearTypeGridFit = 5 };
enum StringAlignment { StringAlignmentNear = 0, StringAlignmentCenter = 1, StringAlignmentFar = 2 };
enum StringFormatFlags { StringFormatFlagsNoWrap = 0x1000, StringFormatFlagsNoClip = 0x4000 };
enum FontStyle { FontStyleRegular = 0, FontStyleBold = 1 };
enum CombineMode { CombineModeReplace = 0, CombineModeIntersect = 1 };
struct Color { ARGB v = 0; Color() = default; Color(BYTE a, BYTE r, BYTE g, BYTE b) : v(ARGB(a) << 24 | ARGB(r) << 16 | ARGB(g) << 8 | b) {}
               Color(BYTE r, BYTE g, BYTE b) : Color(255, r, g, b) {} explicit Color(ARGB a) : v(a) {} };
struct PointF { REAL X = 0, Y = 0; PointF() = default; PointF(REAL x, REAL y) : X(x), Y(y) {} };
struct RectF { REAL X = 0, Y = 0, Width = 0, Height = 0; RectF() = default; RectF(REAL x, REAL y, REAL w, REAL h) : X(x), Y(y), Width(w), Height(h) {} };
struct Rect { INT X = 0, Y = 0, Width = 0, Height = 0; Rect() = default; Rect(INT x, INT y, INT w, INT h) : X(x), Y(y), Width(w), Height(h) {} };
#define MU_NOOP(name) template <class... A> Status name(A&&...) { return Ok; }
struct Brush { virtual ~Brush() = default; };
struct SolidBrush : Brush { template <class... A> explicit SolidBrush(A&&...) {} };
struct TextureBrush : Brush { template <class... A> explicit TextureBrush(A&&...) {} MU_NOOP(TranslateTransform) MU_NOOP(ScaleTransform) MU_NOOP(SetWrapMode) };
struct LinearGradientBrush : Brush { template <class... A> explicit LinearGradientBrush(A&&...) {}
  MU_NOOP(SetInterpolationColors) MU_NOOP(SetWrapMode) MU_NOOP(TranslateTransform) MU_NOOP(RotateTransform) MU_NOOP(ScaleTransform) MU_NOOP(SetGammaCorrection) };
struct Pen { template <class... A> explicit Pen(A&&...) {} MU_NOOP(SetLineJoin) MU_NOOP(SetStartCap) MU_NOOP(SetEndCap) };
struct FontFamily { template <class... A> explicit FontFamily(A&&...) {} };
struct Region { template <class... A> explicit Region(A&&...) {} };
struct Font { template <class... A> explicit Font(A&&...) {} };
struct StringFormat { template <class... A> explicit StringFormat(A&&...) {} MU_NOOP(SetAlignment) MU_NOOP(SetLineAlignment) MU_NOOP(SetFormatFlags) };
struct GraphicsPath { template <class... A> explicit GraphicsPath(A&&...) {}
  MU_NOOP(AddArc) MU_NOOP(AddPolygon) MU_NOOP(AddString) MU_NOOP(AddLine) MU_NOOP(AddEllipse) MU_NOOP(AddRectangle) MU_NOOP(AddBezier) MU_NOOP(CloseFigure) MU_NOOP(StartFigure) MU_NOOP(Reset) };
struct Image { virtual ~Image() = default; UINT GetWidth() const { return 0; } UINT GetHeight() const { return 0; } Status GetLastStatus() const { return GenericError; } };
struct Bitmap : Image { template <class... A> explicit Bitmap(A&&...) {} static Bitmap* FromStream(IStream*) { return nullptr; } MU_NOOP(GetHBITMAP) };
typedef UINT GraphicsState;
struct Graphics { template <class... A> explicit Graphics(A&&...) {}
  MU_NOOP(SetSmoothingMode) MU_NOOP(SetPixelOffsetMode) MU_NOOP(SetInterpolationMode) MU_NOOP(SetTextRenderingHint) MU_NOOP(SetCompositingQuality)
  MU_NOOP(FillPath) MU_NOOP(DrawPath) MU_NOOP(FillRectangle) MU_NOOP(DrawRectangle) MU_NOOP(FillEllipse) MU_NOOP(DrawEllipse) MU_NOOP(DrawLine)
  MU_NOOP(DrawImage) MU_NOOP(DrawString) MU_NOOP(SetClip) MU_NOOP(ResetClip) MU_NOOP(Clear) MU_NOOP(TranslateTransform) MU_NOOP(ScaleTransform)
  MU_NOOP(RotateTransform) MU_NOOP(ResetTransform) MU_NOOP(Restore)
  GraphicsState Save() { return 0; } };
#undef MU_NOOP
struct GdiplusStartupInput {};
inline Status GdiplusStartup(ULONG_PTR*, const GdiplusStartupInput*, void*) { return Ok; }
inline void GdiplusShutdown(ULONG_PTR) {}
}  // namespace Gdiplus
