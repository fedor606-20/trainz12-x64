// Unit U8 of Render3DCore_7c: Jet::ViewPort, transcribed from the TS12 assembly.
//
// 0xf4 bytes; see Render3DCoreCamera.h for the offsets. The Layer base is the local RenderSystem implementation:
// its constructor/destructor/assignment and ConvertToWindow are called by name. The embedded ViewPoint (+0x84,
// 0x70 bytes) is the local U9 scene implementation; its heap children are managed by SimpleRemainViewPoint.cpp.
// The seven traversal/render slots (Begin 0x10073550, End 0x100736b0, Update 0x100737f0, Render 0x100738d0,
// GetElementAt 0x10073b40, GetAllWithin 0x10073c10, RenderLayer 0x10073d90) are transcriptions too; they drive
// the shared RenderSystem Display/RenderingCacheManager exports and the local ViewPoint and Camera bodies.
#include <jet/Render3DCoreCamera.h>
#include <jet/Geometry.h>
#include "SimpleRemain.h"

#include <windows.h>
#include <tlhelp32.h>

#include <cstring>
#include <cstdio>
#include <cwchar>
#include <new>
#include <typeinfo>

namespace Jet {

namespace {

using namespace SolidsDetail;

HMODULE OrigModule()
{
    static HMODULE module = [] {
        HMODULE m = GetModuleHandleA("Render3DCore_7c_orig.dll");
        return m ? m : LoadLibraryA("Render3DCore_7c_orig.dll");
    }();
    return module;
}

template <class F>
F OrigProc(const char* name)
{
    HMODULE m = OrigModule();
    return m ? reinterpret_cast<F>(GetProcAddress(m, name)) : nullptr;
}

float X87CopyRet(float x)
{
    float r;
    X87Copy(r, x);
    return r;
}

void AssignEmbeddedViewPoint(void* dst, const void* src)
{
    *static_cast<ViewPoint*>(dst) = *static_cast<const ViewPoint*>(src);
}

void DropViewPoint(void* viewPoint)
{
    if (!viewPoint) return;
    static_cast<ViewPoint*>(viewPoint)->~ViewPoint();
    Alloc::Delete(viewPoint);
}

}  // namespace

unsigned long ViewPort::numViewports = 0;
unsigned long ViewPort::traversalNumber = 0;

ViewPort::ViewPort()
    : Layer(nullptr, PString("Not initialised"), 0, false)
{
    camera = nullptr;
    renderFlags = 1;
    userData = 0;
    viewportNumber = numViewports;
    ++numViewports;
    renderHint = RENDER_DEFAULT;
    windowViewport = true;
    closestDistance = 1.0f;
    InitializeViewPoint();
    Initialize(nullptr, nullptr);
}

ViewPort::ViewPort(Camera* camera_, LayerGroup* group)
    : Layer(group, PString("ViewPort"), 0, true)
{
    camera = nullptr;
    renderFlags = 1;
    userData = 0;
    viewportNumber = numViewports;
    ++numViewports;
    renderHint = RENDER_DEFAULT;
    windowViewport = true;
    closestDistance = 1.0f;
    InitializeViewPoint();

    // The original reads this->group (the Layer ctor resolves a null group to the manager root).
    Rect clipped{};
    LayerGroup* resolved = GetParent();
    if (resolved) resolved->GetClippedGroupViewRect(clipped);
    Initialize(camera_, &clipped);
}

ViewPort::ViewPort(Camera* camera_, const Rect& rect, LayerGroup* group)
    : Layer(group, PString("ViewPort"), 0, true)
{
    camera = nullptr;
    renderFlags = 1;
    userData = 0;
    viewportNumber = numViewports;
    ++numViewports;
    renderHint = RENDER_DEFAULT;
    windowViewport = true;
    closestDistance = 1.0f;
    InitializeViewPoint();
    Initialize(camera_, &rect);
}

ViewPort::ViewPort(const ViewPort& o) : Layer(o)
{
    camera = o.camera;
    extents = o.extents;
    clearColor.r = X87CopyRet(o.clearColor.r);
    clearColor.g = X87CopyRet(o.clearColor.g);
    clearColor.b = X87CopyRet(o.clearColor.b);
    clearColor.a = X87CopyRet(o.clearColor.a);
    clearDepth = X87CopyRet(o.clearDepth);
    clearStencil = o.clearStencil;
    clearMode = o.clearMode;
    renderFlags = o.renderFlags;
    userData = o.userData;
    viewportNumber = o.viewportNumber;
    windowViewport = o.windowViewport;
    renderHint = o.renderHint;
    alphaMaskReference = X87CopyRet(o.alphaMaskReference);
    viewportFlags = o.viewportFlags;
    closestDistance = X87CopyRet(o.closestDistance);
    aspectX = X87CopyRet(o.aspectX);
    aspectY = X87CopyRet(o.aspectY);
    visibleList = o.visibleList;
    std::memcpy(viewPoint, o.viewPoint, sizeof viewPoint);
}

ViewPort& ViewPort::operator=(const ViewPort& o)
{
    if (this == &o) return *this;
    Layer::operator=(o);
    camera = o.camera;
    extents = o.extents;
    clearColor.r = X87CopyRet(o.clearColor.r);
    clearColor.g = X87CopyRet(o.clearColor.g);
    clearColor.b = X87CopyRet(o.clearColor.b);
    clearColor.a = X87CopyRet(o.clearColor.a);
    clearDepth = X87CopyRet(o.clearDepth);
    clearStencil = o.clearStencil;
    clearMode = o.clearMode;
    renderFlags = o.renderFlags;
    userData = o.userData;
    viewportNumber = o.viewportNumber;
    windowViewport = o.windowViewport;
    renderHint = o.renderHint;
    alphaMaskReference = X87CopyRet(o.alphaMaskReference);
    viewportFlags = (viewportFlags & ~1u) | (o.viewportFlags & 1u);
    closestDistance = X87CopyRet(o.closestDistance);
    aspectX = X87CopyRet(o.aspectX);
    aspectY = X87CopyRet(o.aspectY);
    visibleList = o.visibleList;
    AssignEmbeddedViewPoint(viewPoint, o.viewPoint);
    return *this;
}

ViewPort::~ViewPort()
{
    DropViewPoint(*reinterpret_cast<void**>(viewPoint + 0x10));  // +0x94
    DropViewPoint(*reinterpret_cast<void**>(viewPoint + 0x0c));  // +0x90
    visibleList.count = 0;
    if (visibleList.data) {
        Alloc::Delete(visibleList.data);
        visibleList.data = nullptr;
    }
}

void ViewPort::InitializeViewPoint()
{
    void** vp = reinterpret_cast<void**>(viewPoint);
    vp[0] = Kernel();                  // +0x84
    vp[1] = nullptr;                   // +0x88
    vp[2] = &visibleList;              // +0x8c
    vp[3] = nullptr;                   // +0x90
    vp[4] = nullptr;                   // +0x94
    vp[5] = nullptr;                   // +0x98
    vp[6] = this;                      // +0x9c
    vp[0x5c / 4] = nullptr;            // +0xe0
    vp[0x60 / 4] = nullptr;            // +0xe4
    vp[0x64 / 4] = nullptr;            // +0xe8
    vp[0x68 / 4] = nullptr;            // +0xec
    *reinterpret_cast<float*>(viewPoint + 0x6c) = 0.0f;  // +0xf0
}

void __cdecl ViewPort::Initialize(Camera* camera_, const Rect* rect)
{
    camera = camera_;
    if (rect) {
        extents = *rect;
        if (extents.h < extents.w) {
            aspectX = static_cast<float>(extents.h) / static_cast<float>(extents.w);
            aspectY = 1.0f;
        } else {
            aspectX = 1.0f;
            aspectY = static_cast<float>(extents.w) / static_cast<float>(extents.h);
        }
    } else {
        aspectX = 1.0f;
        aspectY = 1.0f;
        extents = Rect{0, 0, 0, 0};
    }

    clearColor = Color{0.2f, 0.2f, 0.2f, 1.0f};
    viewportFlags &= ~1u;
    SetVisible(true);
    clearDepth = 1.0f;
    clearStencil = 0;
    clearMode = 7;
    windowViewport = true;
    closestDistance = 1.0f;

    RenderKernel* kernel = Kernel();
    OS* os = kernel ? kernel->GetOS() : nullptr;
    Options* options = os ? os->GetOptions() : nullptr;
    if (options) options->Get("AlphaMaskValue", alphaMaskReference, 0.0f);
}

void __cdecl ViewPort::SetLocalPosition(int x, int y)
{
    extents.x = x;
    extents.y = y;
}

void __cdecl ViewPort::GetLocalPosition(int& x, int& y) const
{
    x = extents.x;
    y = extents.y;
}

void __cdecl ViewPort::GetPosition(int& x, int& y) const
{
    Point p{extents.x, extents.y};
    ConvertToWindow(p);
    x = p.x;
    y = p.y;
}

void __cdecl ViewPort::SetSize(int w, int h)
{
    extents.w = w;
    extents.h = h;
    if (h < w) {
        aspectX = static_cast<float>(h) / static_cast<float>(w);
        aspectY = 1.0f;
    } else {
        aspectX = 1.0f;
        aspectY = static_cast<float>(w) / static_cast<float>(h);
    }
}

void __cdecl ViewPort::GetSize(int& w, int& h) const
{
    w = extents.w;
    h = extents.h;
}

void __cdecl ViewPort::SetLetterBoxMode(bool enabled)
{
    if ((viewportFlags & 1u) == (enabled ? 1u : 0u)) return;
    viewportFlags ^= ((enabled ? 1u : 0u) ^ viewportFlags) & 1u;
    Camera* cam = camera;
    if (!cam) return;
    if (viewportFlags & 1u) {
        const int height = static_cast<int>(static_cast<float>(extents.h) * 0.5625f + 0.5f);
        const int inset = static_cast<int>(static_cast<float>(extents.h - height) * 0.5f + 0.5f);
        extents.y += inset;
        extents.h = height;
        cam->SetPerspective(cam->GetVerticalFOV(), 0.5625f);
    } else {
        const int height = static_cast<int>(static_cast<float>(extents.h) * 1.7777778f + 0.5f);
        const int delta = height - extents.h;
        extents.y += static_cast<int>(-0.5f - static_cast<float>(delta) * 0.5f);
        extents.h = height;
        const float aspect = static_cast<float>(extents.w) / static_cast<float>(extents.h);
        cam->SetPerspective(cam->GetVerticalFOV(), aspect);
    }
}

void __cdecl ViewPort::Translate(int dx, int dy)
{
    extents.x += dx;
    extents.y += dy;
}

void __cdecl ViewPort::Scale(float scale)
{
    extents.w = static_cast<int>(static_cast<float>(extents.w) * scale);
    extents.h = static_cast<int>(static_cast<float>(extents.h) * scale);
}

void __cdecl ViewPort::Scale(float sx, float sy)
{
    extents.w = static_cast<int>(static_cast<float>(extents.w) * sx);
    extents.h = static_cast<int>(static_cast<float>(extents.h) * sy);
}

void __cdecl ViewPort::Transform(Vector3& v)
{
    Point p{extents.x, extents.y};
    ConvertToWindow(p);
    const float x = AddSS(MulSS(static_cast<float>(extents.w - 1), v.x), static_cast<float>(p.x));
    const float y = AddSS(MulSS(static_cast<float>(extents.h - 1), SubSS(1.0f, v.y)), static_cast<float>(p.y));
    v.x = x;
    v.y = y;
}

bool __cdecl ViewPort::CanRender()
{
    RenderKernel* kernel = Kernel();
    Display* display = kernel ? kernel->GetDisplay() : nullptr;
    if (!display) return false;
    const Size& size = display->GetTargetSize();
    return extents.x < size.w && extents.y < size.h && extents.w > 0 && extents.h > 0;
}

bool __cdecl ViewPort::Collides(const Vector2&) const
{
    return true;
}

bool __cdecl ViewPort::Collides(const Vector2&, const Vector2&) const
{
    return true;
}

void __cdecl ViewPort::Clear()
{
}

void __cdecl ViewPort::SetClearColor(const Color& color)
{
    clearColor = color;
}

void __cdecl ViewPort::SetClearDepth(float depth)
{
    clearDepth = depth;
}

void __cdecl ViewPort::SetClearStencil(long value)
{
    clearStencil = static_cast<unsigned long>(value);
}

void __cdecl ViewPort::SetClearMode(unsigned long mode)
{
    clearMode = mode;
}

const Color& __cdecl ViewPort::GetClearColor() const
{
    return clearColor;
}

float __cdecl ViewPort::GetClearDepth() const
{
    return clearDepth;
}

unsigned long __cdecl ViewPort::GetClearStencil() const
{
    return clearStencil;
}

unsigned long __cdecl ViewPort::GetClearMode() const
{
    return clearMode;
}

const Rect& __cdecl ViewPort::GetLocalExtents() const
{
    return extents;
}

void __cdecl ViewPort::GetExtents(Rect& rect) const
{
    rect = extents;
    ConvertToWindow(reinterpret_cast<Point&>(rect));  // the original converts the x/y pair of the rect
}

int __cdecl ViewPort::GetLocalX() const
{
    return extents.x;
}

int __cdecl ViewPort::GetX() const
{
    Point p{extents.x, extents.y};
    ConvertToWindow(p);
    return p.x;
}

int __cdecl ViewPort::GetLocalY() const
{
    return extents.y;
}

int __cdecl ViewPort::GetY() const
{
    Point p{extents.x, extents.y};
    ConvertToWindow(p);
    return p.y;
}

int __cdecl ViewPort::GetWidth() const
{
    return extents.w;
}

int __cdecl ViewPort::GetHeight() const
{
    return extents.h;
}

void __cdecl ViewPort::SetCamera(Camera* value)
{
    camera = value;
}

Camera* __cdecl ViewPort::GetCamera() const
{
    return camera;
}

bool __cdecl ViewPort::GetLetterBoxMode() const
{
    return (viewportFlags & 1u) != 0;
}

void __cdecl ViewPort::AdjustAspectRatio(float& x, float& y) const
{
    x = MulSS(aspectX, x);
    y = MulSS(aspectY, y);
}

const Array<VisibleElement, 128>& __thiscall ViewPort::GetVisibleList() const
{
    return visibleList;
}

void __cdecl ViewPort::WindowSpaceConvert(Rect& rect) const
{
    if (!windowViewport) return;
    RenderKernel* kernel = Kernel();
    Display* display = kernel ? kernel->GetDisplay() : nullptr;
    if (!display) return;
    const Size& size = display->GetTargetSize();
    rect.y = (size.h - rect.h) - rect.y;
}

void __cdecl ViewPort::SetUserData(unsigned long value)
{
    userData = value;
}

unsigned long __cdecl ViewPort::GetUserData() const
{
    return userData;
}

void __cdecl ViewPort::SetRenderHint(RenderHint hint)
{
    renderHint = hint;
}

RenderHint __cdecl ViewPort::GetRenderHint() const
{
    return renderHint;
}

void __cdecl ViewPort::SetRenderFlags(unsigned long flags)
{
    renderFlags = flags;
}

unsigned long __cdecl ViewPort::GetRenderFlags() const
{
    return renderFlags;
}

unsigned long __cdecl ViewPort::GetViewportNumber() const
{
    return viewportNumber;
}

void __cdecl ViewPort::SetWindowViewport(bool enabled)
{
    windowViewport = enabled;
}

bool __cdecl ViewPort::GetWindowViewport() const
{
    return windowViewport;
}

void __cdecl ViewPort::SetAlphaMaskReference(float value)
{
    alphaMaskReference = value;
}

float __cdecl ViewPort::GetAlphaMaskReference() const
{
    return alphaMaskReference;
}

unsigned long __cdecl ViewPort::GetTraversalNumber()
{
    return traversalNumber;
}

void __cdecl ViewPort::ViewTransformPoint(Vector3& point)
{
    if (!camera) {
        point.x = point.y = point.z = 0.0f;
        return;
    }
    const Matrix4& m = camera->GetGlobalViewTransform();
    const float w = AddSS(AddSS(AddSS(MulSS(m.m[11], point.z), MulSS(m.m[7], point.y)),
                                MulSS(m.m[3], point.x)),
                          m.m[15]);
    const float inverse = DivSS(1.0f, w);
    const float x = MulSS(AddSS(AddSS(AddSS(MulSS(m.m[8], point.z), MulSS(m.m[4], point.y)),
                                     MulSS(m.m[0], point.x)),
                               m.m[12]),
                          inverse);
    const float y = MulSS(AddSS(AddSS(AddSS(MulSS(m.m[9], point.z), MulSS(m.m[5], point.y)),
                                     MulSS(m.m[1], point.x)),
                               m.m[13]),
                          inverse);
    const float z = MulSS(AddSS(AddSS(AddSS(MulSS(m.m[10], point.z), MulSS(m.m[6], point.y)),
                                     MulSS(m.m[2], point.x)),
                               m.m[14]),
                          inverse);
    point.x = x;
    point.y = y;
    point.z = z;

    const float depth = SubSS(0.0f, z);
    if (depth > camera->GetNearClipDistance()) {
        const float savedDepth = depth;
        camera->Perspective(point);
        Transform(point);
        point.z = savedDepth;
        RenderKernel* kernel = Kernel();
        Display* display = kernel ? kernel->GetDisplay() : nullptr;
        if (display) {
            const Size& size = display->GetTargetSize();
            point.x = SubSS(SubSS(static_cast<float>(size.w), point.x), 1.0f);
            point.y = SubSS(SubSS(static_cast<float>(size.h), point.y), 1.0f);
        }
    } else {
        point.z = -1.0f;
    }
}

// ---- the seven traversal/render slots (U8 cutover batch 5) ---------------------------------------------------

namespace {

// One trace handle per slot: the retail bodies keep a module static (0x100dc65c / 0x100dc660), register the
// point on first use and call TracePoint with the stored handle afterwards.
int g_updateTrace = -1;
int g_renderTrace = -1;

// The retail Display object carries the viewport record Begin/End maintain at +0x0c..+0x38: the scale of the
// extents inside the clipped rect (+0x0c/+0x10) and its origin (+0x14/+0x18), the clipped rect (+0x1c..+0x28)
// and the unclipped extents (+0x2c..+0x38). No reader of it is local; the bytes are kept exact anyway.
struct DisplayViewportRecord {
    float scaleX;   // +0x0c extents.w / clipped.w
    float scaleY;   // +0x10 extents.h / clipped.h
    float offsetX;  // +0x14 extents.x - clipped.x
    float offsetY;  // +0x18 extents.y - clipped.y
    Rect clipped;   // +0x1c x0, y0, w, h (y window space)
    Rect full;      // +0x2c the layer extents
};
JET_LAYOUT32(sizeof(DisplayViewportRecord) == 0x30);

DisplayViewportRecord& ViewRecord(Display* display)
{
    return *reinterpret_cast<DisplayViewportRecord*>(reinterpret_cast<char*>(display) + 0x0c);
}

RenderingCacheManager* CacheManager(RenderKernel* kernel)
{
    return reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<unsigned char*>(kernel) + 0x6c);
}

// The retail hit tests cast the camera's scene (an Element*) to Particle with msvcr80's __RTDynamicCast
// against the module's own RTTI descriptors (Element 0x100c1260, Particle 0x100c127c). The runtime compares
// the descriptors it walks against the two passed pointers, so the pair has to come from the module that
// built the object: this module's pair for our objects and the renamed original's pair for its own (the
// differential fixture drives both). An object from any other module (trainz.exe) fails both attempts, which
// is what the retail body does with its own pair.
using DynamicCastFn = void* (__cdecl*)(void*, long, void*, void*, int);

DynamicCastFn LegacyDynamicCast()
{
    // the retail body calls msvcr80's walker; our own CRT's copy is the fallback outside the game process
    static DynamicCastFn cast = []() -> DynamicCastFn {
        HMODULE crt = GetModuleHandleA("msvcr80.dll");
        if (crt == nullptr) {
            // SxS can load the legacy CRT in a different activation context
            const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
            if (snapshot != INVALID_HANDLE_VALUE) {
                MODULEENTRY32W entry{};
                entry.dwSize = sizeof entry;
                for (BOOL ok = Module32FirstW(snapshot, &entry); ok; ok = Module32NextW(snapshot, &entry)) {
                    if (_wcsicmp(entry.szModule, L"msvcr80.dll") == 0) {
                        crt = entry.hModule;
                        break;
                    }
                }
                CloseHandle(snapshot);
            }
        }
        if (crt)
            if (FARPROC fn = GetProcAddress(crt, "__RTDynamicCast")) return reinterpret_cast<DynamicCastFn>(fn);
        if (HMODULE ours = GetModuleHandleA("vcruntime140.dll"))
            if (FARPROC fn = GetProcAddress(ours, "__RTDynamicCast")) return reinterpret_cast<DynamicCastFn>(fn);
        return nullptr;
    }();
    return cast;
}

void* CastToParticle(Element* element, void* elementDesc, void* particleDesc)
{
    if (element == nullptr || elementDesc == nullptr) return nullptr;
    DynamicCastFn cast = LegacyDynamicCast();
    return cast ? cast(element, 0, elementDesc, particleDesc, 0) : nullptr;
}

Particle* AsParticle(Element* element)
{
    if (element == nullptr) return nullptr;
    void* ourElement = const_cast<void*>(static_cast<const void*>(&typeid(Element)));
    void* ourParticle = const_cast<void*>(static_cast<const void*>(&typeid(Particle)));
    if (void* p = CastToParticle(element, ourElement, ourParticle)) return static_cast<Particle*>(p);
    HMODULE orig = OrigModule();
    if (orig == nullptr) return nullptr;
    // the original's Element/Particle TypeDescriptors (image RVAs 0xc1260 / 0xc127c, not exported)
    auto* origElement = reinterpret_cast<void*>(reinterpret_cast<char*>(orig) + 0xc1260);
    auto* origParticle = reinterpret_cast<void*>(reinterpret_cast<char*>(orig) + 0xc127c);
    return static_cast<Particle*>(CastToParticle(element, origElement, origParticle));
}

}  // namespace

// 0x10073550: cache begin, then the clipped viewport record, the depth/alpha defaults and the 3D projection.
void __cdecl ViewPort::Begin()
{
    if (Layer::GetLayerManager() == nullptr) return;
    RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    CacheManager(kernel)->Begin(display, this, false);
    const Size& target = display->GetTargetSize();
    int x = extents.x;
    int y = extents.y;
    int x1 = extents.w + x;
    int y1 = extents.h + y;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (target.w < x1) x1 = target.w;
    if (target.h < y1) y1 = target.h;
    const int w = x1 - x;
    const int h = y1 - y;
    DisplayViewportRecord& record = ViewRecord(display);
    record.scaleX = static_cast<float>(extents.w) / static_cast<float>(w);
    record.scaleY = static_cast<float>(extents.h) / static_cast<float>(h);
    record.offsetX = static_cast<float>(extents.x - x);
    record.offsetY = static_cast<float>(extents.y - y);
    record.clipped.x = x;
    record.clipped.y = y;
    record.clipped.w = w;
    record.clipped.h = h;
    record.full.x = extents.x;
    record.full.y = extents.y;
    record.full.w = extents.w;
    record.full.h = extents.h;
    const Rect viewport{x, target.h - h - y, w, h};
    display->SetViewport(viewport);
    display->SetDepthWriteMode(true);
    display->SetDepthTestMode(true);
    camera->SetProjected3D(kernel);
    display->SetAlphaTestMode(true);
    display->SetAlphaTestFunction(static_cast<DFunction>(5), alphaMaskReference);  // DFUNCTION_GREATER
}

// 0x100736b0: cache end, the depth/lighting/alpha defaults and the unclipped extents back over the record.
void __cdecl ViewPort::End()
{
    RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    CacheManager(kernel)->End(display, this);
    display->SetDepthWriteMode(true);
    display->SetDepthTestMode(true);
    display->SetLightingMode(false);
    display->SetAlphaTestMode(false);
    DisplayViewportRecord& record = ViewRecord(display);
    record.scaleX = 1.0f;
    record.scaleY = 1.0f;
    record.offsetX = 0.0f;
    record.offsetY = 0.0f;
    record.clipped = record.full;
}

// 0x100737f0: trace point, a traversal tick, then rebuild the embedded ViewPoint from the camera. The dt
// argument is unused in the retail body.
void __cdecl ViewPort::Update(float)
{
    if (g_updateTrace < 0) g_updateTrace = Profile::RegisterTracePoint("ViewPort::Update");
    Profile::TracePoint(g_updateTrace);
    ++traversalNumber;
    auto* point = reinterpret_cast<ViewPoint*>(viewPoint);
    point->RemoveAll();
    point->Update(camera);
}

// 0x100738d0: trace point, stencil test off, then the ViewPoint's draw.
void __cdecl ViewPort::Render()
{
    if (g_renderTrace < 0) g_renderTrace = Profile::RegisterTracePoint("ViewPort::Render");
    Profile::TracePoint(g_renderTrace);
    Display* display = Kernel()->GetDisplay();
    display->SetStencilTestMode(false, false);
    reinterpret_cast<ViewPoint*>(viewPoint)->Render(*this);
}

// 0x10073b40: ray-cast the camera's scene root when the near distance is zero (or a NaN) and return the hit.
Element* __cdecl ViewPort::GetElementAt(const Vector2& point)
{
    Camera* cam = camera;
    if (cam == nullptr) return nullptr;
    // the retail guard is UCOMISS/LAHF/TEST 0x44/JNP: return null when the near distance is exactly zero (a NaN
    // near distance is unordered and continues, like every other compare in these bodies)
    const float nearDistance = *reinterpret_cast<const float*>(reinterpret_cast<const char*>(cam) + 0x140);
    if (nearDistance == 0.0f) return nullptr;
    Particle* root = AsParticle(cam->GetScene());
    if (root == nullptr) return nullptr;
    const Ray ray = cam->GetRay(point.x, point.y);
    CollisionResult result;
    result.element = nullptr;
    result.hit = Vector3{0.0f, 0.0f, 0.0f};
    result.distance = 100000.0f;
    return root->TestCollision(ray, result, nullptr) ? result.element : nullptr;
}

// 0x10073c10: the clipping planes of the two points, then the scene root's hits in them, appended to the
// caller's list. The temporary plane and particle lists are freed on the way out.
void __cdecl ViewPort::GetAllWithin(const Vector2& a, const Vector2& b, ElementPtrList& elements)
{
    Camera* cam = camera;
    Particle* root = cam ? AsParticle(cam->GetScene()) : nullptr;
    if (root == nullptr) return;
    PlaneList planes;
    cam->GetClippingPlanes(a.x, a.y, b.x, b.y, planes);
    ParticlePtrList found;
    root->GetAllWithin(planes, found);
    for (auto i = found.First(); i != found.End(); ++i) elements.Add(*i);
}

// 0x10073d90: each visible viewer gets the layer's visible list and this port through its slot 2, then the
// base renders the layer itself (which drives this port's Begin/Render/End). The retail walk reads the first
// item slot of every chunk before it looks at the count, so an empty chunk still presents its data[0] once
// (kept; real lists never hold one).
void __cdecl ViewPort::RenderLayer(SystemResourceViewerList& list)
{
    if (IsVisible() && list.head != nullptr) {
        SystemResourceViewerList::Chunk* const head = list.head;
        SystemResourceViewerList::Chunk* chunk = head;
        SystemResourceViewer** item = &chunk->data[0];
        for (;;) {
            VCall<void>(*item, 0x08, &visibleList, this);
            ++item;
            if (item >= &chunk->data[chunk->count]) {
                chunk = chunk->next;
                if (chunk == head) break;
                item = &chunk->data[0];
            }
        }
    }
    Layer::RenderLayer(list);
}

}  // namespace Jet
