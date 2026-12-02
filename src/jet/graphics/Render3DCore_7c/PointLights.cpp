// Unit U7 of Render3DCore_7c: Jet::OmniLight, Jet::ParallelLight and Jet::SpotLight, transcribed from the TS12
// assembly. See Render3DCoreLights.h for the layouts.
//
// The position/direction slots are DisplayLight's Slot2..Slot5 here: ParallelLight overrides slot 4
// (SetLightDirection) and slot 5 (GetLightDirection); OmniLight's direction is the static zero vector. The
// exported virtual names alias the plain methods (implemented.d `name=symbol`).
//
// BatchCalculateDiffuse (0x100426c0, 0x1004d9e0, 0x10070800) is local: the lighting-begin cache, the per-vertex
// diffuse sums and the saturating colour adds are transcribed operand order by operand order. The distance uses
// the LUT-seeded x87 reciprocal square root (0x10042a6a / 0x10070df1), the 3x3 product is the module's unnamed
// helper 0x10008c10, and SpotLight's exponent goes through msvcr80's _CIpow like the original's import.
#include <jet/Render3DCoreBounds.h>
#include <jet/Render3DCoreLights.h>
#include <jet/RenderSystem.h>

#include <windows.h>

#include <cmath>
#include <cstring>
#include <new>

#include "../RenderSystem_7c/LegacyPower.h"

namespace Jet {

namespace {

float fadd(float a, float b)
{
    __asm {
        movss xmm0, a
        addss xmm0, b
        movss a, xmm0
    }
    return a;
}

float fsub(float a, float b)
{
    __asm {
        movss xmm0, a
        subss xmm0, b
        movss a, xmm0
    }
    return a;
}

float fmul(float a, float b)
{
    __asm {
        movss xmm0, a
        mulss xmm0, b
        movss a, xmm0
    }
    return a;
}

float fdiv(float a, float b)
{
    __asm {
        movss xmm0, a
        divss xmm0, b
        movss a, xmm0
    }
    return a;
}

float X87Copy(float f)
{
    unsigned int u;
    std::memcpy(&u, &f, 4);
    if ((u & 0x7f800000u) == 0x7f800000u && (u & 0x007fffffu) && !(u & 0x00400000u))
        u |= 0x00400000u;
    std::memcpy(&f, &u, 4);
    return f;
}

void CopyX87(float& d, float s)
{
    d = X87Copy(s);
}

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

// The bounding volume is U3's class and these notifications are local bodies, so call it directly.

void BvRecalculateGlobalOrientation(void* bv)
{
    BoundsAccess::RecalculateGlobalOrientation(static_cast<ParticleBoundingVolume*>(bv));
}

void BvSetOrientationChanged(void* bv, const Quaternion& oldOrientation, const Quaternion& newOrientation)
{
    static_cast<ParticleBoundingVolume*>(bv)->SetOrientationChanged(oldOrientation, newOrientation);
}

struct DisplayLightMirror {
    void* vftable;
    int type;
    float field[18];
};
JET_LAYOUT32(sizeof(DisplayLightMirror) == 0x50);

void CopyDisplayLight(DisplayLight& dst, const DisplayLight& src)
{
    DisplayLightMirror& d = *reinterpret_cast<DisplayLightMirror*>(&dst);
    const DisplayLightMirror& s = *reinterpret_cast<const DisplayLightMirror*>(&src);
    d.type = s.type;
    for (int i = 0; i < 18; ++i) d.field[i] = X87Copy(s.field[i]);
}

const Quaternion& BvGlobalOrientation(void* bv)
{
    return *reinterpret_cast<const Quaternion*>(static_cast<char*>(bv) + 0x88);
}

// the direction stored at +0x18c for a global orientation quaternion (the original computes it in SSE order)
void DirectionFromOrientation(Vector3& direction, const Quaternion& q)
{
    const float z2 = fmul(q.z, 2.0f);
    const float y2 = fmul(q.y, 2.0f);
    const float x2 = fmul(q.x, 2.0f);

    const float xz = fmul(q.x, z2);
    const float wy = fmul(q.w, y2);
    const float sum1 = fadd(xz, wy);

    const float yy = fmul(y2, q.y);
    const float xx = fmul(x2, q.x);
    const float sum2 = fadd(xx, yy);
    const float oneMinus = fsub(1.0f, sum2);

    const float yz = fmul(z2, q.y);
    const float wx = fmul(x2, q.w);
    const float diff = fsub(yz, wx);

    direction.x = fsub(-0.0f, sum1);
    direction.y = fsub(-0.0f, diff);
    direction.z = fsub(-0.0f, oneMinus);
}

// ---- BatchCalculateDiffuse helpers ------------------------------------------------------------------------------

// KernelStandard's exported StdMath::s_sqrtLUT, resolved by name like the original's import read
// (SolidsMath.cpp resolves the same export; an older import-link form exports a pointer to the array).
const unsigned int* SqrtLut()
{
    static const unsigned int* table = []() -> const unsigned int* {
        HMODULE module = GetModuleHandleA("KernelStandard_7c.dll");
        if (module == nullptr) return nullptr;
        auto symbol = reinterpret_cast<const unsigned int*>(GetProcAddress(module, "?s_sqrtLUT@StdMath@Jet@@0PAIA"));
        if (symbol == nullptr) return nullptr;
        if (symbol[0] >= 0x800000u) {  // a pointer, not mantissa bits
            const unsigned int* deref = *reinterpret_cast<const unsigned int* const*>(symbol);
            if (deref != nullptr) return deref;
        }
        return symbol;
    }();
    return table;
}

// the 1/sqrt seed: the exponent half and the LUT's mantissa half, exactly the original's inline sequence
unsigned int LutSeedBits(float value)
{
    unsigned int bits;
    std::memcpy(&bits, &value, 4);
    unsigned int seed = ((0x17cu - ((bits >> 23) & 0xffu)) << 22) & 0xff800000u;
    const unsigned int* const table = SqrtLut();
    if (table != nullptr) seed |= table[(bits >> 15) & 0x1ffu];
    return seed;
}

// 0x10042a6a..0x10042ad4 / 0x10070df1..0x10070e99: two Newton steps on the LUT seed in x87, rounded to float
// once at the end. The caller multiplies the result by the squared length to get the distance.
float InvSqrtSteps(float d2)
{
    const unsigned int seedBits = LutSeedBits(d2);
    float seed;
    std::memcpy(&seed, &seedBits, 4);
    volatile float d2v = d2;
    volatile float seedv = seed;
    volatile float half = 0.5f;
    volatile double threeHalves = 1.5;
    float result;
#if defined(_M_IX86)
    __asm {
        fld qword ptr [threeHalves]
        fld dword ptr [d2v]
        fmul dword ptr [half]
        fld dword ptr [seedv]
        fld st(0)
        fmul st, st(1)
        fmul st, st(2)
        fsubr st, st(3)
        fmulp st(1), st(0)
        fld st(0)
        fmul st, st(1)
        fmulp st(2), st(0)
        fld st(2)
        fsubrp st(2), st(0)
        fmulp st(1), st(0)
        fstp dword ptr [result]
        fstp st(0)
    }
#else
    const double halfd = static_cast<double>(d2) * 0.5;
    double y = static_cast<double>(seedv);
    y = (1.5 - (y * y) * halfd) * y;
    y = (1.5 - (y * y) * halfd) * y;
    result = static_cast<float>(y);
#endif
    return result;
}

// 0x10008c10: out = a * b for 3x3 row-major matrices, the original's lane order
void Mul3x3(const float* a, const float* b, float* out)
{
    out[0] = fadd(fadd(fmul(a[0], b[0]), fmul(a[1], b[3])), fmul(a[2], b[6]));
    out[1] = fadd(fadd(fmul(a[0], b[1]), fmul(a[1], b[4])), fmul(a[2], b[7]));
    out[2] = fadd(fadd(fmul(a[0], b[2]), fmul(a[1], b[5])), fmul(a[2], b[8]));
    out[3] = fadd(fadd(fmul(a[3], b[0]), fmul(a[4], b[3])), fmul(a[5], b[6]));
    out[4] = fadd(fadd(fmul(a[3], b[1]), fmul(a[4], b[4])), fmul(a[5], b[7]));
    out[5] = fadd(fadd(fmul(a[3], b[2]), fmul(a[4], b[5])), fmul(a[5], b[8]));
    out[6] = fadd(fadd(fmul(a[6], b[0]), fmul(a[7], b[3])), fmul(a[8], b[6]));
    out[7] = fadd(fadd(fmul(a[6], b[1]), fmul(a[7], b[4])), fmul(a[8], b[7]));
    out[8] = fadd(fadd(fmul(a[6], b[2]), fmul(a[7], b[5])), fmul(a[8], b[8]));
}

// msvcr80's _CIpow (the original calls it through its import): base^exponent in x87, then times factor,
// rounded to float once. The call clobbers the XMM registers, so the whole sequence lives in one assembly
// block (LegacyPower.h resolves the entry point).
__declspec(noinline) float CrtPowMul(float base, float exponent, float factor)
{
    static const auto ciPow = FindLegacyCiPow();
    if (!ciPow) return static_cast<float>(std::pow(static_cast<double>(base), static_cast<double>(exponent)) *
                                          static_cast<double>(factor));
    float result;
#if defined(_M_IX86)
    __asm {
        fld dword ptr [base]
        fld dword ptr [exponent]
        call dword ptr [ciPow]
        fmul dword ptr [factor]
        fstp dword ptr [result]
    }
#else
    result = static_cast<float>(std::pow(static_cast<double>(base), static_cast<double>(exponent)) *
                                static_cast<double>(factor));
#endif
    return result;
}

// 0x10070d21: the spot cutoff in radians through the x87 cos, with the multiply kept in extended precision
float CosDegrees(float cutoff)
{
    volatile float degToRad = 0.017453292f;
    float result;
#if defined(_M_IX86)
    __asm {
        fld dword ptr [cutoff]
        fmul dword ptr [degToRad]
        fcos
        fstp dword ptr [result]
    }
#else
    result = static_cast<float>(std::cos(static_cast<double>(cutoff) * 0.017453292));
#endif
    return result;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// OmniLight (0x1003e5b0, 0x10042190..0x10042d00)

OmniLight::OmniLight() : Light(static_cast<DLightTypes>(1))
{
    const Color white{1.0f, 1.0f, 1.0f, 1.0f};
    SetDiffuse(white);
    SetConstantAttenuation(0.0f);
    SetLinearAttenuation(0.5f);
    SetQuadraticAttenuation(0.0f);
}

OmniLight::OmniLight(const Vector3& position, float radius, const Color& color)
    : Light(static_cast<DLightTypes>(1), position, radius)
{
    SetDiffuse(color);
    SetConstantAttenuation(0.0f);
    SetLinearAttenuation(0.0f);
    SetQuadraticAttenuation(fdiv(1.0f, fmul(fmul(radius, radius), 0.1f)));
    SetLightPosition(position);
}

OmniLight::OmniLight(const OmniLight& o)
    : Light(o), unknown180(o.unknown180), unknown184(o.unknown184), unknown188(o.unknown188)
{
    CopyX87(unknown180, o.unknown180);
    CopyX87(unknown184, o.unknown184);
    CopyX87(unknown188, o.unknown188);
}

OmniLight::~OmniLight() {}

OmniLight& OmniLight::operator=(const OmniLight& o)
{
    AssignLightState(o);
    CopyX87(unknown180, o.unknown180);
    CopyX87(unknown184, o.unknown184);
    CopyX87(unknown188, o.unknown188);
    return *this;
}

// 0x422b0
Particle* __cdecl OmniLight::CreateInstance() const
{
    OmniLight* const instance = static_cast<OmniLight*>(Alloc::New(sizeof(OmniLight)));
    if (!instance) return nullptr;
    ::new (instance) OmniLight();
    InitInstance(*instance);
    return static_cast<Particle*>(instance);
}

// 0x3e5b0
int __cdecl OmniLight::GetID() const
{
    return 8;
}

// 0x42350
bool __cdecl OmniLight::IsOfType(int id) const
{
    return id == 8 || id == 5 || id == 1;
}

// 0x42370
void __cdecl OmniLight::InitInstance(OmniLight& o) const
{
    Particle::InitInstance(o);
    CopyDisplayLight(o, *this);
    o.lightingBegin = 0;
    CopyX87(o.unknown180, unknown180);
    CopyX87(o.unknown184, unknown184);
    CopyX87(o.unknown188, unknown188);
}

// 0x423d0: the original's field list (the type word, spot exponent and cutoff are not compared)
bool __cdecl OmniLight::operator==(const OmniLight& o) const
{
    if (lightingBegin != o.lightingBegin) return false;

    const Vector3& p1 = GetLightPosition();
    const Vector3& p2 = o.GetLightPosition();
    if (!(p1.x == p2.x && p1.y == p2.y && p1.z == p2.z)) return false;

    const Color& a1 = GetAmbient();
    const Color& a2 = o.GetAmbient();
    if (!(a1.r == a2.r && a1.g == a2.g && a1.b == a2.b && a1.a == a2.a)) return false;
    const Color& d1 = GetDiffuse();
    const Color& d2 = o.GetDiffuse();
    if (!(d1.r == d2.r && d1.g == d2.g && d1.b == d2.b && d1.a == d2.a)) return false;
    const Color& s1 = GetSpecular();
    const Color& s2 = o.GetSpecular();
    if (!(s1.r == s2.r && s1.g == s2.g && s1.b == s2.b && s1.a == s2.a)) return false;

    if (!(GetConstantAttenuation() == o.GetConstantAttenuation() &&
          GetLinearAttenuation() == o.GetLinearAttenuation() &&
          GetQuadraticAttenuation() == o.GetQuadraticAttenuation()))
        return false;
    if (!(unknown180 == o.unknown180 && unknown184 == o.unknown184 && unknown188 == o.unknown188)) return false;
    return GetRange() == o.GetRange();
}

// 0x426c0: the light position is cached at +0x180 once (transformed by the first matrix and then by the inverse
// of the second, both with the w divide) and lightingBegin is cleared. Every vertex closer than the range gets
// the diffuse colour scaled by the distance fade and the normal dot, added to its colour item.
void __cdecl OmniLight::BatchCalculateDiffuse(Display* display, int count, LightVertexPtr positions,
                                              LightVertexPtr normals, LightColorPtr colors, const Matrix4& world,
                                              const Matrix4& view, Material* material) const
{
    (void)display;
    float* const cache = &const_cast<OmniLight*>(this)->unknown180;
    if (lightingBegin) {
        const Vector3& p = GetLightPosition();
        const float px = p.x, py = p.y, pz = p.z;
        const float* const wm = world.m;
        const float x = fadd(fadd(fadd(fmul(wm[8], pz), fmul(wm[4], py)), fmul(wm[0], px)), wm[12]);
        const float y = fadd(fadd(fadd(fmul(wm[9], pz), fmul(wm[5], py)), fmul(wm[1], px)), wm[13]);
        const float z = fadd(fadd(fadd(fmul(wm[10], pz), fmul(wm[6], py)), fmul(wm[2], px)), wm[14]);
        const float w = fadd(fadd(fadd(fmul(wm[11], pz), fmul(wm[7], py)), fmul(wm[3], px)), wm[15]);
        const float invW = fdiv(1.0f, w);
        cache[0] = fmul(x, invW);
        cache[1] = fmul(y, invW);
        cache[2] = fmul(z, invW);

        Matrix4 inverted;
        std::memcpy(&inverted, &view, sizeof inverted);
        const float* const vm = inverted.Invert().m;
        const float cx = cache[0], cy = cache[1], cz = cache[2];
        const float x2 = fadd(fadd(fadd(fmul(vm[8], cz), fmul(vm[4], cy)), fmul(vm[0], cx)), vm[12]);
        const float y2 = fadd(fadd(fadd(fmul(vm[9], cz), fmul(vm[5], cy)), fmul(vm[1], cx)), vm[13]);
        const float z2 = fadd(fadd(fadd(fmul(vm[10], cz), fmul(vm[6], cy)), fmul(vm[2], cx)), vm[14]);
        const float w2 = fadd(fadd(fadd(fmul(vm[11], cz), fmul(vm[7], cy)), fmul(vm[3], cx)), vm[15]);
        const float invW2 = fdiv(1.0f, w2);
        cache[0] = fmul(x2, invW2);
        cache[1] = fmul(y2, invW2);
        cache[2] = fmul(z2, invW2);
        const_cast<OmniLight*>(this)->lightingBegin = 0;
    }

    const Color& diffuse = GetDiffuse();
    float dr = diffuse.r, dg = diffuse.g, db = diffuse.b;
    const float da = diffuse.a;
    if (material) {
        const float* const m = reinterpret_cast<const float*>(material);
        dr = fmul(m[0x44 / 4], dr);
        dg = fmul(m[0x48 / 4], dg);
        db = fmul(m[0x4c / 4], db);
    }
    const float range = GetRange();
    const float invRange = fdiv(1.0f, range);

    for (int i = 0; i < count; ++i) {
        const float* const pos = reinterpret_cast<const float*>(
            reinterpret_cast<const unsigned char*>(positions.data) + static_cast<unsigned int>(i) * positions.stride);
        const float* const nrm = reinterpret_cast<const float*>(
            reinterpret_cast<const unsigned char*>(normals.data) + static_cast<unsigned int>(i) * normals.stride);
        unsigned long* const col = reinterpret_cast<unsigned long*>(
            reinterpret_cast<unsigned char*>(colors.data) + static_cast<unsigned int>(i) * colors.stride);

        const float dx = fsub(cache[0], pos[0]);
        const float dy = fsub(cache[1], pos[1]);
        const float dz = fsub(cache[2], pos[2]);
        const float d2 = fadd(fadd(fmul(dx, dx), fmul(dy, dy)), fmul(dz, dz));
        const float dist = fmul(InvSqrtSteps(d2), d2);
        if (!(dist > 0.0f)) continue;
        const float inv = fdiv(1.0f, dist);
        const float dxs = fmul(inv, dx);
        const float dys = fmul(inv, dy);
        const float dzs = fmul(inv, dz);
        const float dot = fadd(fadd(fmul(nrm[2], dzs), fmul(nrm[1], dys)), fmul(nrm[0], dxs));
        if (!(dot > 0.0f)) continue;
        if (!(range > dist)) continue;

        const float fade = fmul(fsub(1.0f, fmul(dist, invRange)), dot);
        Color scaled;
        scaled.r = fmul(dr, fade);
        scaled.g = fmul(dg, fade);
        scaled.b = fmul(db, fade);
        scaled.a = da;
        const unsigned long packed = Display::ConvertColor(scaled);

        const unsigned long d = *col;
        unsigned int b0 = (d & 0xff) + (packed & 0xff);
        if (b0 > 0xff) b0 = 0xff;
        unsigned int b1 = (d & 0xff00) + (packed & 0xff00);
        if (b1 > 0xff00) b1 = 0xff00;
        unsigned int b2 = (d & 0xff0000) + (packed & 0xff0000);
        if (b2 > 0xff0000) b2 = 0xff0000;
        *col = (d & 0xff000000) | b2 | b1 | b0;
    }
}

// slot 4: the shared empty SetLightDirection
int __cdecl OmniLight::Slot4() const
{
    return 0;
}

// slot 5
int __cdecl OmniLight::Slot5() const
{
    return reinterpret_cast<int>(&GetLightDirection());
}

void __cdecl OmniLight::SetLightDirection(const Vector3&)
{
}

// 0x42cb0
const Vector3& __cdecl OmniLight::GetLightDirection() const
{
    static const Vector3 zero{0.0f, 0.0f, 0.0f};
    return zero;
}

// ---------------------------------------------------------------------------------------------------------------
// ParallelLight (0x1004d140..0x1004df00)

ParallelLight::ParallelLight(DLightTypes type) : Light(type)
{
    SetRange(100000.0f);
    const Color white{1.0f, 1.0f, 1.0f, 1.0f};
    SetDiffuse(white);

    void* const bv = GetBoundingVolume();
    if (*reinterpret_cast<unsigned char*>(static_cast<char*>(bv) + 4) & 0x20) BvRecalculateGlobalOrientation(bv);
    const Quaternion& q = BvGlobalOrientation(bv);
    CopyX87(globalOrientation.x, q.x);
    CopyX87(globalOrientation.y, q.y);
    CopyX87(globalOrientation.z, q.z);
    CopyX87(globalOrientation.w, q.w);
    DirectionFromOrientation(lightDirection, globalOrientation);
}

ParallelLight::ParallelLight(const Vector3& position, const Quaternion& orientation, float radius, const Color& color,
                             DLightTypes type)
    : Light(type, position, radius)
{
    void* const bv = GetBoundingVolume();
    BvSetOrientationChanged(bv, GetOrientation(), orientation);
    Quaternion& q = const_cast<Quaternion&>(GetOrientation());
    CopyX87(q.x, orientation.x);
    CopyX87(q.y, orientation.y);
    CopyX87(q.z, orientation.z);
    CopyX87(q.w, orientation.w);

    SetDiffuse(color);

    if (*reinterpret_cast<unsigned char*>(static_cast<char*>(bv) + 4) & 0x20) BvRecalculateGlobalOrientation(bv);
    const Quaternion& g = BvGlobalOrientation(bv);
    CopyX87(globalOrientation.x, g.x);
    CopyX87(globalOrientation.y, g.y);
    CopyX87(globalOrientation.z, g.z);
    CopyX87(globalOrientation.w, g.w);
    DirectionFromOrientation(lightDirection, globalOrientation);
}

ParallelLight::ParallelLight(const ParallelLight& o)
    : Light(o), unknown180(o.unknown180), unknown184(o.unknown184), unknown188(o.unknown188),
      lightDirection(o.lightDirection), globalOrientation(o.globalOrientation)
{
}

ParallelLight::~ParallelLight() {}

ParallelLight& ParallelLight::operator=(const ParallelLight& o)
{
    AssignLightState(o);
    CopyX87(unknown180, o.unknown180);
    CopyX87(unknown184, o.unknown184);
    CopyX87(unknown188, o.unknown188);
    CopyX87(lightDirection.x, o.lightDirection.x);
    CopyX87(lightDirection.y, o.lightDirection.y);
    CopyX87(lightDirection.z, o.lightDirection.z);
    CopyX87(globalOrientation.x, o.globalOrientation.x);
    CopyX87(globalOrientation.y, o.globalOrientation.y);
    CopyX87(globalOrientation.z, o.globalOrientation.z);
    CopyX87(globalOrientation.w, o.globalOrientation.w);
    return *this;
}

// 0x4d310
Particle* __cdecl ParallelLight::CreateInstance() const
{
    ParallelLight* const instance = static_cast<ParallelLight*>(Alloc::New(sizeof(ParallelLight)));
    if (!instance) return nullptr;
    ::new (instance) ParallelLight(DLIGHT_DEFAULT);
    InitInstance(*instance);
    return static_cast<Particle*>(instance);
}

// 0x4d3b0
int __cdecl ParallelLight::GetID() const
{
    return 7;
}

// 0x4d3c0
bool __cdecl ParallelLight::IsOfType(int id) const
{
    return id == 7 || id == 5 || id == 1;
}

// 0x4d3e0
void __cdecl ParallelLight::InitInstance(ParallelLight& o) const
{
    Particle::InitInstance(o);
    CopyDisplayLight(o, *this);
    o.lightingBegin = 0;
    CopyX87(o.globalOrientation.x, globalOrientation.x);
    CopyX87(o.globalOrientation.y, globalOrientation.y);
    CopyX87(o.globalOrientation.z, globalOrientation.z);
    CopyX87(o.globalOrientation.w, globalOrientation.w);
    CopyX87(o.unknown180, unknown180);
    CopyX87(o.unknown184, unknown184);
    CopyX87(o.unknown188, unknown188);
    CopyX87(o.lightDirection.x, lightDirection.x);
    CopyX87(o.lightDirection.y, lightDirection.y);
    CopyX87(o.lightDirection.z, lightDirection.z);
}

// 0x4d490
void __cdecl ParallelLight::SetLightDirection(const Vector3& direction)
{
    const Vector3 target{fsub(-0.0f, direction.x), fsub(-0.0f, direction.y), fsub(-0.0f, direction.z)};
    const Vector3 up{1.0f, 0.0f, 0.0f};
    Quaternion q;
    q.SetZAxis(target, up);
    if (Particle* const parent = GetParent()) parent->GlobalToLocal(q);
    SetOrientation(q);
}

// 0x4d530
const Vector3& __cdecl ParallelLight::GetLightDirection() const
{
    void* bv = const_cast<ParallelLight*>(this)->GetBoundingVolume();
    if (*reinterpret_cast<unsigned char*>(static_cast<char*>(bv) + 4) & 0x20) BvRecalculateGlobalOrientation(bv);

    const Quaternion& q = BvGlobalOrientation(bv);
    if (!(globalOrientation.w == q.w && globalOrientation.x == q.x && globalOrientation.y == q.y &&
          globalOrientation.z == q.z)) {
        if (*reinterpret_cast<unsigned char*>(static_cast<char*>(bv) + 4) & 0x20) BvRecalculateGlobalOrientation(bv);
        const Quaternion& g = BvGlobalOrientation(bv);
        CopyX87(globalOrientation.x, g.x);
        CopyX87(globalOrientation.y, g.y);
        CopyX87(globalOrientation.z, g.z);
        CopyX87(globalOrientation.w, g.w);
        DirectionFromOrientation(lightDirection, globalOrientation);
    }
    return lightDirection;
}

extern "C" void __cdecl ParallelSetLightDirectionC(ParallelLight* self, const Vector3* direction)
{
    self->SetLightDirection(*direction);
}

__declspec(naked) int __cdecl ParallelLight::Slot4() const
{
    __asm {
        mov eax, dword ptr [esp + 4]
        mov edx, dword ptr [esp + 8]
        push edx
        push eax
        call ParallelSetLightDirectionC
        add esp, 8
        xor eax, eax
        ret
    }
}

int __cdecl ParallelLight::Slot5() const
{
    return reinterpret_cast<int>(&GetLightDirection());
}

// 0x4d9e0: the light direction is cached at +0x180 once (the 3x3 product of the first matrix and the second's
// transpose rows, helper 0x10008c10) and lightingBegin is cleared. Each normal facing the cached direction gets
// the diffuse colour scaled by the dot, and every vertex gets the converted ambient sum.
void __cdecl ParallelLight::BatchCalculateDiffuse(Display* display, int count, LightVertexPtr positions,
                                                  LightVertexPtr normals, LightColorPtr colors, const Matrix4& world,
                                                  const Matrix4& view, Material* material) const
{
    (void)display;
    (void)positions;
    float* const cache = &const_cast<ParallelLight*>(this)->unknown180;
    if (lightingBegin) {
        const Vector3& dir = GetLightDirection();
        const float* const wm = world.m;
        const float* const vm = view.m;
        const float a[9] = {wm[0], wm[1], wm[2], wm[4], wm[5], wm[6], wm[8], wm[9], wm[10]};
        const float b[9] = {vm[0], vm[4], vm[8], vm[1], vm[5], vm[9], vm[2], vm[6], vm[10]};
        float out[9];
        Mul3x3(a, b, out);
        cache[0] = fadd(fadd(fmul(out[3], dir.y), fmul(out[6], dir.z)), fmul(dir.x, out[0]));
        cache[1] = fadd(fadd(fmul(out[1], dir.x), fmul(out[4], dir.y)), fmul(out[7], dir.z));
        cache[2] = fadd(fadd(fmul(out[2], dir.x), fmul(out[5], dir.y)), fmul(out[8], dir.z));
        const_cast<ParallelLight*>(this)->lightingBegin = 0;
    }

    const Color& diffuse = GetDiffuse();
    float dr = diffuse.r, dg = diffuse.g, db = diffuse.b;
    const float da = diffuse.a;
    const Color& ambient = GetAmbient();
    float ar = ambient.r, ag = ambient.g, ab = ambient.b;
    const float aa = ambient.a;
    if (material) {
        const float* const m = reinterpret_cast<const float*>(material);
        dr = fmul(m[0x44 / 4], dr);
        dg = fmul(m[0x48 / 4], dg);
        db = fmul(m[0x4c / 4], db);
        ar = fmul(m[0x34 / 4], ar);
        ag = fmul(m[0x38 / 4], ag);
        ab = fmul(m[0x3c / 4], ab);
    }
    Color ambientColor;
    ambientColor.r = ar;
    ambientColor.g = ag;
    ambientColor.b = ab;
    ambientColor.a = aa;
    const unsigned long ambientPacked = Display::ConvertColor(ambientColor);
    const unsigned int amb0 = ambientPacked & 0xff;
    const unsigned int amb1 = (ambientPacked >> 8) & 0xff;
    const unsigned int amb2 = (ambientPacked >> 16) & 0xff;

    const float negX = fsub(-0.0f, cache[0]);
    const float negY = fsub(-0.0f, cache[1]);
    const float negZ = fsub(-0.0f, cache[2]);

    for (int i = 0; i < count; ++i) {
        const float* const nrm = reinterpret_cast<const float*>(
            reinterpret_cast<const unsigned char*>(normals.data) + static_cast<unsigned int>(i) * normals.stride);
        unsigned long* const col = reinterpret_cast<unsigned long*>(
            reinterpret_cast<unsigned char*>(colors.data) + static_cast<unsigned int>(i) * colors.stride);

        const float dot = fadd(fadd(fmul(nrm[1], negY), fmul(nrm[2], negZ)), fmul(nrm[0], negX));
        const unsigned long d = *col;
        if (!(dot > 0.0f)) {
            unsigned int b0 = (d & 0xff) + amb0;
            if (b0 > 0xff) b0 = 0xff;
            unsigned int b1 = ((d >> 8) & 0xff) + amb1;
            if (b1 > 0xff) b1 = 0xff;
            unsigned int b2 = ((d >> 16) & 0xff) + amb2;
            if (b2 > 0xff) b2 = 0xff;
            *col = b0 | (d & 0xff000000) | (b2 << 16) | (b1 << 8);
            continue;
        }

        Color scaled;
        scaled.r = fmul(dr, dot);
        scaled.g = fmul(dg, dot);
        scaled.b = fmul(db, dot);
        scaled.a = da;
        const unsigned long packed = Display::ConvertColor(scaled);
        unsigned int b0 = (packed & 0xff) + (d & 0xff) + amb0;
        if (b0 > 0xff) b0 = 0xff;
        unsigned int b1 = ((packed >> 8) & 0xff) + ((d >> 8) & 0xff) + amb1;
        if (b1 > 0xff) b1 = 0xff;
        unsigned int b2 = ((packed >> 16) & 0xff) + ((d >> 16) & 0xff) + amb2;
        if (b2 > 0xff) b2 = 0xff;
        *col = b0 | (d & 0xff000000) | (b2 << 16) | (b1 << 8);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// SpotLight (0x10070440..0x10071110)

SpotLight::SpotLight() : ParallelLight(static_cast<DLightTypes>(2))
{
    const Color white{1.0f, 1.0f, 1.0f, 1.0f};
    SetDiffuse(white);
    SetSpotCutoff(10.0f);
    SetSpotExponent(1.0f);
    SetConstantAttenuation(0.0f);
    SetLinearAttenuation(0.5f);
    SetQuadraticAttenuation(0.0f);
}

SpotLight::SpotLight(const Vector3& position, const Quaternion& orientation, float radius, float cutoff, float exponent,
                     const Color& color)
    : ParallelLight(position, orientation, radius, color, static_cast<DLightTypes>(2))
{
    float clamped = cutoff;
    if (clamped > 90.0f) clamped = 90.0f;
    SetSpotCutoff(clamped);
    SetSpotExponent(exponent);
    SetConstantAttenuation(0.0f);
    SetLinearAttenuation(fdiv(1.0f, fmul(radius, 0.1f)));
    SetQuadraticAttenuation(0.0f);
    SetLightPosition(position);
}

SpotLight::SpotLight(const SpotLight& o)
    : ParallelLight(o), unknown1a8(o.unknown1a8), unknown1ac(o.unknown1ac), unknown1b0(o.unknown1b0)
{
    CopyX87(unknown1a8, o.unknown1a8);
    CopyX87(unknown1ac, o.unknown1ac);
    CopyX87(unknown1b0, o.unknown1b0);
}

SpotLight::~SpotLight() {}

SpotLight& SpotLight::operator=(const SpotLight& o)
{
    ParallelLight::operator=(o);
    CopyX87(unknown1a8, o.unknown1a8);
    CopyX87(unknown1ac, o.unknown1ac);
    CopyX87(unknown1b0, o.unknown1b0);
    return *this;
}

// 0x70540
Particle* __cdecl SpotLight::CreateInstance() const
{
    SpotLight* const instance = static_cast<SpotLight*>(Alloc::New(sizeof(SpotLight)));
    if (!instance) return nullptr;
    ::new (instance) SpotLight();
    InitInstance(*instance);
    return static_cast<Particle*>(instance);
}

// 0x70600
int __cdecl SpotLight::GetID() const
{
    return 9;
}

// 0x70610
bool __cdecl SpotLight::IsOfType(int id) const
{
    return id == 9 || id == 7 || id == 5 || id == 1;
}

// 0x70630
void __cdecl SpotLight::InitInstance(SpotLight& o) const
{
    ParallelLight::InitInstance(o);
    CopyX87(o.unknown1a8, unknown1a8);
    CopyX87(o.unknown1ac, unknown1ac);
    CopyX87(o.unknown1b0, unknown1b0);
}

// 0x70800: the direction is cached at +0x180 and the position at +0x1a8 once per lighting begin. A vertex gets
// the diffuse+ambient colour when its normal faces the light, it is inside the range and inside the spot cone
// (the cosine cutoff compare), scaled by the distance/attenuation and the msvcr80 pow of the cone angle.
void __cdecl SpotLight::BatchCalculateDiffuse(Display* display, int count, LightVertexPtr positions,
                                              LightVertexPtr normals, LightColorPtr colors, const Matrix4& world,
                                              const Matrix4& view, Material* material) const
{
    (void)display;
    float* const dirCache = &const_cast<SpotLight*>(this)->unknown180;
    float* const posCache = &const_cast<SpotLight*>(this)->unknown1a8;
    if (lightingBegin) {
        const Vector3& dir = GetLightDirection();
        const float* const wm = world.m;
        const float* const vm = view.m;
        {
            const float a[9] = {wm[0], wm[1], wm[2], wm[4], wm[5], wm[6], wm[8], wm[9], wm[10]};
            const float b[9] = {vm[0], vm[4], vm[8], vm[1], vm[5], vm[9], vm[2], vm[6], vm[10]};
            float out[9];
            Mul3x3(a, b, out);
            dirCache[0] = fadd(fadd(fmul(out[3], dir.y), fmul(out[6], dir.z)), fmul(out[0], dir.x));
            dirCache[1] = fadd(fadd(fmul(out[1], dir.x), fmul(out[4], dir.y)), fmul(out[7], dir.z));
            dirCache[2] = fadd(fadd(fmul(out[2], dir.x), fmul(out[5], dir.y)), fmul(out[8], dir.z));
        }
        {
            const Vector3& p = GetLightPosition();
            const float px = p.x, py = p.y, pz = p.z;
            const float x = fadd(fadd(fadd(fmul(py, wm[4]), fmul(wm[0], px)), fmul(wm[8], pz)), wm[12]);
            const float y = fadd(fadd(fadd(fmul(pz, wm[9]), fmul(py, wm[5])), fmul(wm[1], px)), wm[13]);
            const float z = fadd(fadd(fadd(fmul(wm[2], px), fmul(wm[6], py)), fmul(pz, wm[10])), wm[14]);
            const float w = fadd(fadd(fadd(fmul(wm[11], pz), fmul(wm[7], py)), fmul(wm[3], px)), wm[15]);
            const float invW = fdiv(1.0f, w);
            posCache[0] = fmul(x, invW);
            posCache[1] = fmul(y, invW);
            posCache[2] = fmul(z, invW);

            Matrix4 inverted;
            std::memcpy(&inverted, &view, sizeof inverted);
            const float* const iv = inverted.Invert().m;
            const float cx = posCache[0], cy = posCache[1], cz = posCache[2];
            const float x2 = fadd(fadd(fadd(fmul(iv[0], cx), fmul(iv[8], cz)), fmul(iv[4], cy)), iv[12]);
            const float y2 = fadd(fadd(fadd(fmul(iv[9], cz), fmul(iv[5], cy)), fmul(iv[1], cx)), iv[13]);
            const float z2 = fadd(fadd(fadd(fmul(iv[10], cz), fmul(iv[6], cy)), fmul(iv[2], cx)), iv[14]);
            const float w2 = fadd(fadd(fadd(fmul(iv[11], cz), fmul(iv[7], cy)), fmul(iv[3], cx)), iv[15]);
            const float invW2 = fdiv(1.0f, w2);
            posCache[0] = fmul(x2, invW2);
            posCache[1] = fmul(y2, invW2);
            posCache[2] = fmul(z2, invW2);
        }
        const_cast<SpotLight*>(this)->lightingBegin = 0;
    }

    const Color& diffuse = GetDiffuse();
    float dr = diffuse.r, dg = diffuse.g, db = diffuse.b;
    const float da = diffuse.a;
    const Color& ambient = GetAmbient();
    float ar = ambient.r, ag = ambient.g, ab = ambient.b;
    const float aa = ambient.a;
    if (material) {
        const float* const m = reinterpret_cast<const float*>(material);
        dr = fmul(m[0x44 / 4], dr);
        dg = fmul(m[0x48 / 4], dg);
        db = fmul(m[0x4c / 4], db);
        ar = fmul(m[0x34 / 4], ar);
        ag = fmul(m[0x38 / 4], ag);
        ab = fmul(m[0x3c / 4], ab);
    }

    const float range = GetRange();
    const float cosCutoff = CosDegrees(GetSpotCutoff());
    const float range01 = fmul(range, 0.1f);
    const float inv01 = fdiv(1.0f, range01);
    const float invAtt = fdiv(1.0f, GetLinearAttenuation());
    const float exponent = GetSpotExponent();

    for (int i = 0; i < count; ++i) {
        const float* const pos = reinterpret_cast<const float*>(
            reinterpret_cast<const unsigned char*>(positions.data) + static_cast<unsigned int>(i) * positions.stride);
        const float* const nrm = reinterpret_cast<const float*>(
            reinterpret_cast<const unsigned char*>(normals.data) + static_cast<unsigned int>(i) * normals.stride);
        unsigned long* const col = reinterpret_cast<unsigned long*>(
            reinterpret_cast<unsigned char*>(colors.data) + static_cast<unsigned int>(i) * colors.stride);

        const float dx = fsub(posCache[0], pos[0]);
        const float dy = fsub(posCache[1], pos[1]);
        const float dz = fsub(posCache[2], pos[2]);
        const float d2 = fadd(fadd(fmul(dx, dx), fmul(dy, dy)), fmul(dz, dz));
        const float dist = fmul(InvSqrtSteps(d2), d2);
        const float inv = fdiv(1.0f, dist);
        const float dys = fmul(dy, inv);
        const float dzs = fmul(dz, inv);
        const float dxs = fmul(inv, dx);
        const float dot = fadd(fadd(fmul(nrm[2], dzs), fmul(nrm[1], dys)), fmul(nrm[0], dxs));
        if (!(dot > 0.0f)) continue;
        if (!(range > dist)) continue;

        const float negY = fsub(-0.0f, dys);
        const float negZ = fsub(-0.0f, dzs);
        const float negX = fsub(-0.0f, dxs);
        float axis = fadd(fadd(fmul(dirCache[1], negY), fmul(dirCache[2], negZ)), fmul(dirCache[0], negX));
        if (axis < 0.0f) axis = 0.0f;
        if (!(axis >= cosCutoff)) continue;

        float factor = fmul(inv, invAtt);
        if (axis > 0.0f) factor = CrtPowMul(axis, exponent, factor);
        if (range01 > dist) factor = fmul(fmul(dist, inv01), factor);

        Color scaled;
        scaled.r = fmul(fadd(fmul(dr, dot), ar), factor);
        scaled.g = fmul(fadd(fmul(dg, dot), ag), factor);
        scaled.b = fmul(fadd(fmul(db, dot), ab), factor);
        scaled.a = fadd(aa, da);
        const unsigned long packed = Display::ConvertColor(scaled);

        const unsigned long d = *col;
        unsigned int b0 = (packed & 0xff) + (d & 0xff);
        if (b0 > 0xff) b0 = 0xff;
        unsigned int b1 = ((packed >> 8) & 0xff) + ((d >> 8) & 0xff);
        if (b1 > 0xff) b1 = 0xff;
        unsigned int b2 = ((packed >> 16) & 0xff) + ((d >> 16) & 0xff);
        if (b2 > 0xff) b2 = 0xff;
        *col = b0 | (d & 0xff000000) | (b2 << 16) | (b1 << 8);
    }
}

// `default constructor closure': the compiler-generated `ParallelLight x;` entry. It is a thiscall with no
// stack arguments that pushes DLightTypes(3) and calls the constructor; a fastcall with an ignored second
// register matches that ABI, and the linker alias gives it the original decorated name.
extern "C" void __fastcall JetParallelLightDefaultCtor(void* self, void*)
{
    ::new (self) ParallelLight(DLIGHT_DEFAULT);
}
#pragma comment(linker, "/alternatename:??_FParallelLight@Jet@@QAEXXZ=_JetParallelLightDefaultCtor@8")

}  // namespace Jet
