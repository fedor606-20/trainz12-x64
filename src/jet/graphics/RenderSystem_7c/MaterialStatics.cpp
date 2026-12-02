// U7's shared module statics and vftables. The seven data statics (DecoratedTypeToken, STRING_NOT_FOUND,
// PluginGroupName, PluginGroupUID, the two results tables and uniqueMatId) are owned by this module: they are
// built at load from the reconstructed values. In retail those objects are zero-filled .data BSS filled by the
// module's own CRT initialisers: three PString nodes over the shared cache ("m.", "StringNotFound",
// "Materials"), the plugin group GUID parsed from its string literal, one result text ("RES_UNKNOWN", shared
// by Material and MaterialManager at 0x10070fac) and a zero unique-material counter.
// The vftables below are still filled from the original when it is present. A few vtable slots are replaced by
// our exported functions; everything else keeps the original's slot value.
//
// Two details that matter to code compiled in trainz.exe / the other DLLs:
//   * an MSVC vftable has the RTTI complete-object locator one pointer BEFORE its first virtual slot;
//     __RTDynamicCast (and C++ exception handling) reads vptr[-1]. Every mirror therefore owns a private
//     word in front of its exported array, filled with the original's locator.
//   * the two replaced NullMaterial virtuals are exported as __cdecl free functions (that is the ABI the
//     differential test calls), but a vftable entry is __thiscall. The slots point to tiny member-function
//     thunks which forward 'this' from ECX to those exports.
#include <windows.h>

#include <cstddef>
#include <cstring>

#include <jet/PString.h>
#include <jet/UId.h>

// this initializer must run before any other unit in this DLL can publish one of these pointers
#pragma warning(disable : 4073)  // initializers put in library initialization area
#pragma init_seg(lib)

void* __cdecl RsU7NullCreateInstance(const void*);
bool __cdecl RsU7NullEquals(const void*, const void*);
extern "C" bool RsFillLocalVtable(unsigned char*, void**, const char*);

// exported data symbols (aliased to the original mangled names in implemented.txt); declared before the
// initialiser below so its member bodies can see them. Their 4-byte storage holds the module-owned values:
// PString node pointers, the UId, the two ResultTable pointers and the 32-bit counter.

alignas(4) unsigned char RsMatDecoratedTypeToken[4];
alignas(4) unsigned char RsMatStringNotFound[4];
alignas(4) unsigned char RsMatPluginGroupName[4];
alignas(4) unsigned char RsMatPluginGroupUid[16];
alignas(4) unsigned char RsMaterialResults[4];            // ResultTable const* const
alignas(4) unsigned char RsMaterialManagerResults[4];     // ResultTable const* const
alignas(4) unsigned char RsMatUniqueMatId[4];

// One dedicated section per vftable: __declspec(allocate) packs variables of different sizes in declaration
// order only inside their own section, so the four bytes in front of each exported array are guaranteed to
// be ours (either 'Meta' or the alignment padding in front of an eight-byte-aligned 23-slot table). CopyVftable
// writes the locator to table[-1] -- the word the game actually reads -- and keeps 'Meta' referenced.
#pragma section("RsVtMat", read, write)
__declspec(allocate("RsVtMat")) void* RsMatVftableMaterialMeta;
__declspec(allocate("RsVtMat")) void* RsMatVftableMaterial[23];

#pragma section("RsVtMatI", read, write)
__declspec(allocate("RsVtMatI")) void* RsMatVftableMaterialInstanceMeta;
__declspec(allocate("RsVtMatI")) void* RsMatVftableMaterialInstance[2];

int RsMatVbtableMaterial[2];        // {0, 0x9c}

#pragma section("RsVtMP", read, write)
__declspec(allocate("RsVtMP")) void* RsMatVftableMaterialPluginMeta;
__declspec(allocate("RsVtMP")) void* RsMatVftableMaterialPlugin[6];

// the original's vftable at 0x100710ac has FOUR slots (0x1005729a, 0x100572a0, 0x10032480, 0x1001dec0);
// the differential test only dumps the first three, which is why the older mirror looked complete.
#pragma section("RsVtFac", read, write)
__declspec(allocate("RsVtFac")) void* RsMatVftablePluginFactoryMeta;
__declspec(allocate("RsVtFac")) void* RsMatVftablePluginFactory[4];

#pragma section("RsVtCfg", read, write)
__declspec(allocate("RsVtCfg")) void* RsMatVftableMaterialConfigMeta;
__declspec(allocate("RsVtCfg")) void* RsMatVftableMaterialConfig[1];

#pragma section("RsVtNull", read, write)
__declspec(allocate("RsVtNull")) void* RsMatVftableNullMaterialMeta;
__declspec(allocate("RsVtNull")) void* RsMatVftableNullMaterial[23];

#pragma section("RsVtNullI", read, write)
__declspec(allocate("RsVtNullI")) void* RsMatVftableNullMaterialInstanceMeta;
__declspec(allocate("RsVtNullI")) void* RsMatVftableNullMaterialInstance[2];

int RsMatVbtableNullMaterial[2];    // {0, 0xa0}

namespace {

HMODULE OrigRs()
{
    static HMODULE const module = GetModuleHandleA("RenderSystem_7c_orig.dll");
    return module;
}

void* OrigSym(const char* name)
{
    HMODULE const module = OrigRs();
    return module ? reinterpret_cast<void*>(GetProcAddress(module, name)) : nullptr;
}

void CopyStatic(void* destination, const char* name, std::size_t size)
{
    if (void* source = OrigSym(name)) std::memcpy(destination, source, size);
}

void CopyVftable(void* table, void* meta, const char* name, std::size_t slots)
{
    void* const source = OrigSym(name);
    if (!source) {
        RsFillLocalVtable(static_cast<unsigned char*>(table), static_cast<void**>(meta), name);
        return;
    }

    auto* const src = static_cast<unsigned char*>(source);
    auto* const dst = static_cast<unsigned char*>(table);
    std::memcpy(dst, src, slots * sizeof(void*));

    void* const locator = *reinterpret_cast<void**>(src - sizeof(void*));
    *static_cast<void**>(meta) = locator;
    std::memcpy(dst - sizeof(void*), &locator, sizeof locator);
}

// A vftable entry has the __thiscall signature of the original virtual (this in ECX), while the exported
// functions above are __cdecl (this on the stack). MSVC emits these members as plain thiscall code addresses,
// so no inline assembler is needed and the x64 harness keeps working too.
struct NullVfThunks {
    void* CreateInstance();
    bool Equals(const void* other);
};

void* NullVfThunks::CreateInstance() { return RsU7NullCreateInstance(this); }
bool NullVfThunks::Equals(const void* other) { return RsU7NullEquals(this, other); }

template <class Fn>
void* SlotAddress(Fn fn)
{
    union { Fn member; void* code; } u;
    u.member = fn;
    return u.code;
}

// A PString is one interned node pointer; the exported static keeps the node reference for the module's
// lifetime, as the retail static does until its destructor runs at unload. The cache interns by text, so the
// node is the same one the original's initialiser made when both modules are loaded together.
void SetPStringNode(void* destination, const char* text)
{
    Jet::PString made(text);
    std::memcpy(destination, &made.node, sizeof made.node);
    made.node = nullptr;
}

// the results tables of Material and MaterialManager both point at the one "RES_UNKNOWN" literal in retail
// (0x10070fac); nothing indexes past the text, so the reconstructed table is that same one word
struct ResultTableText {
    char text[12];
};
const ResultTableText kMaterialResults = {"RES_UNKNOWN"};

// one initialiser builds every exported data object; it runs at module load, before any exported function can
// hand one of the pointers to the game
struct MirrorStatics {
    MirrorStatics()
    {
        SetPStringNode(RsMatDecoratedTypeToken, "m.");
        SetPStringNode(RsMatStringNotFound, "StringNotFound");
        SetPStringNode(RsMatPluginGroupName, "Materials");
        // Render3DCore registers its material plugins with this group UID; a zero value puts them in another
        // group and every material lookup fails.
        *reinterpret_cast<Jet::UId*>(RsMatPluginGroupUid) = Jet::UId("C58F5BDE-D667-43f9-8ACE-86BF5B3EEA08");
        *reinterpret_cast<const void**>(RsMaterialResults) = &kMaterialResults;
        *reinterpret_cast<const void**>(RsMaterialManagerResults) = &kMaterialResults;
        // RsMatUniqueMatId stays zero: the retail counter is zero-filled BSS and InitInstance counts from 0

        CopyVftable(RsMatVftableMaterial, &RsMatVftableMaterialMeta, "??_7Material@Jet@@6B01@@",
                    sizeof RsMatVftableMaterial / sizeof RsMatVftableMaterial[0]);
        CopyVftable(RsMatVftableMaterialInstance, &RsMatVftableMaterialInstanceMeta,
                    "??_7Material@Jet@@6BPluginInstance@1@@",
                    sizeof RsMatVftableMaterialInstance / sizeof RsMatVftableMaterialInstance[0]);
        CopyStatic(RsMatVbtableMaterial, "??_8Material@Jet@@7B@", sizeof RsMatVbtableMaterial);
        if (!OrigSym("??_8Material@Jet@@7B@")) {
            RsMatVbtableMaterial[0] = 0;
            RsMatVbtableMaterial[1] = 0x9c;
        }
        CopyVftable(RsMatVftableMaterialPlugin, &RsMatVftableMaterialPluginMeta,
                    "??_7MaterialPlugin@Jet@@6B@",
                    sizeof RsMatVftableMaterialPlugin / sizeof RsMatVftableMaterialPlugin[0]);
        CopyVftable(RsMatVftablePluginFactory, &RsMatVftablePluginFactoryMeta,
                    "??_7?$PluginFactoryBase@VMaterial@Jet@@@Jet@@6B@",
                    sizeof RsMatVftablePluginFactory / sizeof RsMatVftablePluginFactory[0]);
        CopyVftable(RsMatVftableMaterialConfig, &RsMatVftableMaterialConfigMeta,
                    "??_7MaterialConfig@Jet@@6B@",
                    sizeof RsMatVftableMaterialConfig / sizeof RsMatVftableMaterialConfig[0]);
        CopyVftable(RsMatVftableNullMaterial, &RsMatVftableNullMaterialMeta,
                    "??_7NullMaterial@Jet@@6BMaterial@1@@",
                    sizeof RsMatVftableNullMaterial / sizeof RsMatVftableNullMaterial[0]);
        CopyVftable(RsMatVftableNullMaterialInstance, &RsMatVftableNullMaterialInstanceMeta,
                    "??_7NullMaterial@Jet@@6BPluginInstance@1@@",
                    sizeof RsMatVftableNullMaterialInstance / sizeof RsMatVftableNullMaterialInstance[0]);
        CopyStatic(RsMatVbtableNullMaterial, "??_8NullMaterial@Jet@@7B@", sizeof RsMatVbtableNullMaterial);
        if (!OrigSym("??_8NullMaterial@Jet@@7B@")) {
            RsMatVbtableNullMaterial[0] = 0;
            RsMatVbtableNullMaterial[1] = 0xa0;
        }

        // the two NullMaterial virtuals of this unit now resolve into our code; compare_vtables still sees local
        // slots on both sides, and the rest of both tables is byte-for-byte the original's
        RsMatVftableNullMaterial[0] = SlotAddress(&NullVfThunks::CreateInstance);
        RsMatVftableNullMaterial[1] = SlotAddress(&NullVfThunks::Equals);
    }
} mirrorStatics;

}  // namespace

// the original's Material::InitInstance (0x100331b0) reads uniqueMatId and then increments it; NullMaterial's
// twin at 0x10037a20 does the same. The counter is module-owned now: the next id comes out of the exported
// static and the increment is the same read-then-add the original does.
extern "C" unsigned long RsMatNextUniqueId()
{
    return static_cast<unsigned long>(
        InterlockedExchangeAdd(reinterpret_cast<volatile LONG*>(RsMatUniqueMatId), 1));
}
