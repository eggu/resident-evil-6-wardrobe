// Live textures (RE5 Wardrobe's live_textures.cpp for RE6): a painted texture file put into the game's loaded texture
// of that name, so a Parts, Tint or Preset change shows at once. The parts worker makes the files (parts.cpp); here, on
// the render thread (Present), one per frame is put in:
//   sResource +0x30 (0xf28330) with flag 0x80 returns the loaded rTexture (DTI 0x1866638, vtable 0x16e5f34) with a
//   counted reference, dropped with 0xf2e590 as the game does (0x50dcdd). Its texture object (vtable 0x16f03a8) is at
//   +0xd4 (stored by the loader 0x10dffd2, read for drawing 0x5e2bc8) and holds the IDirect3DTexture9 at +0x34 (0x1256b6f).
// The loader drops top mips by the quality setting, so the file level matching the live level 0 is looked up and every
// level must match. A managed texture is refilled in place; any other is replaced by a managed copy and the old one is
// kept alive for a while (queued draws may name it). Anything that does not match is left alone, with a log line.
#include <d3d9.h>
#include <cstdio>
#include <deque>
#include <map>
#include "live.h"
#include "resolve.h"
#include "wardrobe.h"

static const unsigned kTextureObject = 0xd4, kObjectTexture = 0x34, kObjectSize = 0x54;
// Live models (hidden parts, body shape): the loaded rModel (DTI 0x1864998, vtable 0x16dd790; its loader 0xf43570) keeps the
// vertex count at +0x90, the index count at +0x94, the vertex bytes at +0xa0 and its index buffer object (vtable
// 0x16f211c) at +0xa4, filled from the file's indices in order (0xf43b62..0xf43bb1). That object holds the
// IDirect3DIndexBuffer9 at +0x20, made managed and write-only (0x1288100): it is locked and filled again in place.
// The vertex buffer object at +0xa8 (0x12573c0, filled from the file's vertices in order 0xf43b1e..0xf43b44) is made the
// same way, its IDirect3DVertexBuffer9 at +0x20 too.
static const unsigned kModelVertices = 0x90, kModelIndices = 0x94, kModelVertexBytes = 0xa0, kModelIndexObject = 0xa4, kModelVertexObject = 0xa8, kIndexObjectBuffer = 0x20;
static CRITICAL_SECTION liveLock; // queue, blinkWanted, worn, shownKeys
static struct LockInit {
    LockInit() { InitializeCriticalSection(&liveLock); }
} lockInit;
static std::deque<LiveJob> queue;
static LiveJob blinkWanted;
static bool blinkRequest = false;
static std::vector<std::pair<int, uint8_t>> worn;
struct Shown {
    IDirect3DTexture9 *texture;
    std::string key, path; // path as the archive spells it (the lookup's)
};
static std::map<std::string, Shown> shownLooks; // lower-case path -> the look put on that Direct3D texture
static std::deque<LiveModelJob> modelQueue;
struct ShownModel {
    IDirect3DIndexBuffer9 *buffer;
    std::string key, path;
};
static std::map<std::string, ShownModel> shownModels; // lower-case path -> the hidden parts and shape put in that model
// render thread only
static int modelState = 0; // 0 not checked, 1 ready, -1 off
static int state = 0; // 0 not checked, 1 ready, -1 off
static void *textureVtable, *vertexVtable; // of this device's Direct3D objects
static RetireList<IDirect3DTexture9 *> retired;
static LiveJob blink;
static unsigned blinkFrame = 0;
static bool blinkShown = false, blinkActive = false;

void live_submit(const LiveJob &job) {
    EnterCriticalSection(&liveLock);
    for (auto it = queue.begin(); it != queue.end();) // a newer look of the same texture replaces a waiting one
        it = it->path == job.path ? queue.erase(it) : it + 1;
    queue.push_back(job);
    LeaveCriticalSection(&liveLock);
}
void live_submit_model(const LiveModelJob &job) {
    EnterCriticalSection(&liveLock);
    for (auto it = modelQueue.begin(); it != modelQueue.end();)
        it = it->path == job.path ? modelQueue.erase(it) : it + 1;
    modelQueue.push_back(job);
    LeaveCriticalSection(&liveLock);
}
std::map<std::string, std::string> live_models_shown() {
    std::map<std::string, std::string> out;
    EnterCriticalSection(&liveLock);
    for (const auto &m : shownModels)
        out[m.first] = m.second.key;
    LeaveCriticalSection(&liveLock);
    return out;
}
void live_blink(const LiveJob &job) {
    EnterCriticalSection(&liveLock);
    blinkWanted = job, blinkRequest = true;
    LeaveCriticalSection(&liveLock);
}
bool live_ready() { return state == 1; }
std::vector<std::pair<int, uint8_t>> live_worn() {
    EnterCriticalSection(&liveLock);
    std::vector<std::pair<int, uint8_t>> out = worn;
    LeaveCriticalSection(&liveLock);
    return out;
}
std::map<std::string, std::string> live_shown() {
    std::map<std::string, std::string> out;
    EnterCriticalSection(&liveLock);
    for (const auto &s : shownLooks)
        out[s.first] = s.second.key;
    LeaveCriticalSection(&liveLock);
    return out;
}

typedef void(__attribute__((thiscall)) * ReleaseFn)(void *);
static void release_resource(void *resource) { ((ReleaseFn)exe.release)(resource); }

static bool check(IDirect3DDevice9 *device) {
    if (!exe.ok(Group::Textures))
        return log_line(("Live textures off, not found: " + exe.missing[(int)Group::Textures] + " (changes show at the next load)").c_str()), false;
    IDirect3DTexture9 *probe = nullptr; // the vtable every Direct3D texture of this device has
    if (FAILED(device->CreateTexture(4, 4, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &probe, nullptr)) || !probe)
        return log_line("Live textures off: no test texture"), false;
    textureVtable = *(void **)probe;
    probe->Release();
    log_line("Live textures ready");
    return true;
}

static bool check_models(IDirect3DDevice9 *device) {
    IDirect3DVertexBuffer9 *probe = nullptr;
    if (!exe.ok(Group::Vertices))
        log_line(("Live body shape off, not found: " + exe.missing[(int)Group::Vertices] + " (it shows at the next load)").c_str());
    else if (SUCCEEDED(device->CreateVertexBuffer(32, D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &probe, nullptr)) && probe)
        vertexVtable = *(void **)probe, probe->Release();
    if (!exe.ok(Group::Models))
        return log_line(("Live models off, not found: " + exe.missing[(int)Group::Models] + " (hidden parts show at the next load)").c_str()), false;
    return true;
}
// The loaded index buffer of a game model that has these counts, or null (`why` says what is not as it should be).
// `positions`: its vertex buffer too, or null.
static IDirect3DIndexBuffer9 *loaded_indices(const std::string &path, uint32_t vertices, uint32_t count, uint32_t vertexBytes, std::string &why,
                                             IDirect3DVertexBuffer9 **positions) {
    void *resource = loaded_resource(exe.modelDti, path.c_str());
    if (!resource)
        return why = "not loaded", nullptr;
    BYTE *m = (BYTE *)resource;
    IDirect3DIndexBuffer9 *buffer = nullptr;
    D3DINDEXBUFFER_DESC desc{};
    if (!readable(m, kModelVertexObject + 4) || *(uintptr_t *)m != exe.modelVtable)
        why = "not a model resource";
    else if (*(uint32_t *)(m + kModelVertices) != vertices || *(uint32_t *)(m + kModelIndices) != count || *(uint32_t *)(m + kModelVertexBytes) != vertexBytes)
        why = "another model is loaded under that name";
    else {
        BYTE *object = *(BYTE **)(m + kModelIndexObject);
        buffer = readable(object, kIndexObjectBuffer + 4) && *(uintptr_t *)object == exe.indexObjectVtable ? *(IDirect3DIndexBuffer9 **)(object + kIndexObjectBuffer) : nullptr;
        if (!readable(buffer, 4) || FAILED(buffer->GetDesc(&desc)) || desc.Format != D3DFMT_INDEX16 || desc.Size < count * 2 || desc.Pool != D3DPOOL_MANAGED)
            why = "its index buffer is not as expected", buffer = nullptr;
        if (buffer && positions) {
            object = *(BYTE **)(m + kModelVertexObject);
            auto *v = readable(object, kIndexObjectBuffer + 4) ? *(IDirect3DVertexBuffer9 **)(object + kIndexObjectBuffer) : nullptr;
            D3DVERTEXBUFFER_DESC d{};
            if (vertexVtable && readable(v, 4) && *(void **)v == vertexVtable && SUCCEEDED(v->GetDesc(&d)) && d.Size >= vertexBytes && d.Pool == D3DPOOL_MANAGED)
                *positions = v;
            else
                why = "its vertex buffer is not as expected", buffer = nullptr;
        }
    }
    release_resource(resource);
    return buffer;
}
// Puts a model's indices (and vertices) into its loaded buffers, both or neither. Logs one line.
static IDirect3DIndexBuffer9 *put_model(const LiveModelJob &job) {
    std::string why;
    IDirect3DVertexBuffer9 *positions = nullptr;
    bool whole = job.indices && job.indices->size() == job.indexCount * 2u && (!job.positions || job.positions->size() == job.vertexBytes);
    IDirect3DIndexBuffer9 *buffer = whole ? loaded_indices(job.path, job.vertices, job.indexCount, job.vertexBytes, why, job.positions ? &positions : nullptr)
                                          : (why = "no indices", nullptr);
    void *bits = nullptr, *rows = nullptr;
    if (buffer && positions && (FAILED(positions->Lock(0, job.vertexBytes, &rows, 0)) || !rows))
        why = "the vertex buffer does not lock", buffer = nullptr;
    else if (buffer && SUCCEEDED(buffer->Lock(0, job.indexCount * 2, &bits, 0)) && bits) {
        if (rows)
            memcpy(rows, job.positions->data(), job.vertexBytes);
        memcpy(bits, job.indices->data(), job.indices->size());
        buffer->Unlock();
        why = "in place";
    } else if (buffer)
        why = "the index buffer does not lock", buffer = nullptr;
    if (rows)
        positions->Unlock();
    if (why != "not loaded")
        log_line(("Live: model " + job.path + (buffer ? " updated" : " not updated") + ": " + why + " (" +
                  (job.key.empty() ? std::string("as loaded") : job.key) + ")").c_str());
    return buffer;
}

// The loaded Direct3D texture of a game texture, with its rTexture (release it) and texture object; null when not
// loaded or anything in the chain is not what it should be.
static IDirect3DTexture9 *loaded_texture(const std::string &path, void *&resource, BYTE *&object, std::string &why) {
    object = nullptr;
    resource = loaded_resource(exe.textureDti, path.c_str());
    if (!resource)
        return why = "not loaded", nullptr;
    BYTE *r = (BYTE *)resource;
    if (!readable(r, kTextureObject + 4) || *(uintptr_t *)r != exe.textureVtable)
        return why = "not a texture resource", nullptr;
    object = *(BYTE **)(r + kTextureObject);
    if (!readable(object, kObjectSize) || *(uintptr_t *)object != exe.textureObjectVtable)
        return why = "no texture object", nullptr;
    IDirect3DTexture9 *texture = *(IDirect3DTexture9 **)(object + kObjectTexture);
    if (!readable(texture, 4) || *(void **)texture != textureVtable || texture->GetType() != D3DRTYPE_TEXTURE)
        return why = "no Direct3D texture", nullptr;
    return texture;
}
// Copies the file's levels from `first` into a texture's levels.
static bool fill(IDirect3DTexture9 *texture, const TexInfo &t, const uint8_t *file, int first, int levels) {
    for (int i = 0; i < levels; i++) {
        int k = first + i;
        LevelRows r = level_rows(t.format, t.width >> k, t.height >> k, t.sizes[k]);
        if (!r.rows) // the game's short 2x2/1x1 levels: as they are
            continue;
        D3DLOCKED_RECT lock;
        if (FAILED(texture->LockRect(i, &lock, nullptr, 0)))
            return false;
        for (size_t y = 0; y < r.rows; y++)
            memcpy((BYTE *)lock.pBits + y * lock.Pitch, file + t.offsets[k] + y * r.bytes, r.bytes < (size_t)lock.Pitch ? r.bytes : (size_t)lock.Pitch);
        texture->UnlockRect(i);
    }
    return true;
}
// Puts a TEX file into the loaded texture of that name. Logs one line unless quiet; `shown` gets the Direct3D texture
// that now has the look.
static bool put(IDirect3DDevice9 *device, const std::string &path, const std::vector<uint8_t> &file, const std::string &what, bool quiet,
                IDirect3DTexture9 **shown = nullptr) {
    TexInfo t;
    std::string why;
    void *resource = nullptr;
    BYTE *object;
    bool done = false;
    char line[512];
    IDirect3DTexture9 *old = tex_parse(file.data(), file.size(), t) ? loaded_texture(path, resource, object, why) : (why = "the file does not read", nullptr);
    D3DFORMAT format = tex_dxt1(t.format) ? D3DFMT_DXT1 : D3DFMT_DXT5; // a specular map: its DXT1 blocks (else "format differs")
    D3DSURFACE_DESC desc{};
    int first = -1, levels = 0;
    if (old) {
        std::vector<std::pair<int, int>> sizes;
        levels = (int)old->GetLevelCount();
        for (int i = 0; i < levels && SUCCEEDED(old->GetLevelDesc(i, &desc)) && desc.Format == format; i++)
            sizes.emplace_back((int)desc.Width, (int)desc.Height);
        old->GetLevelDesc(0, &desc);
        first = sizes.empty() ? -1 : live_first_level(t, sizes[0].first, sizes[0].second);
        if ((int)sizes.size() != levels || !live_levels_match(t, first, sizes))
            why = "its format or levels differ from the file", old = nullptr;
    }
    if (old && desc.Pool == D3DPOOL_MANAGED) {
        done = fill(old, t, file.data(), first, levels);
        why = done ? "in place" : "a level does not lock";
        if (done && shown)
            *shown = old;
    } else if (old) { // not managed: a managed copy in its place, the old one kept for a while
        IDirect3DTexture9 *fresh = nullptr;
        if (SUCCEEDED(device->CreateTexture(desc.Width, desc.Height, levels, 0, format, D3DPOOL_MANAGED, &fresh, nullptr)) && fresh &&
            fill(fresh, t, file.data(), first, levels)) {
            *(IDirect3DTexture9 **)(object + kObjectTexture) = fresh;
            retired.add(old);
            done = true, why = "replaced (pool " + std::to_string(desc.Pool) + ")";
            if (shown)
                *shown = fresh;
        } else {
            if (fresh)
                fresh->Release();
            why = "no managed copy could be made";
        }
    }
    if (resource)
        release_resource(resource);
    if (!quiet && why != "not loaded") { // a texture not loaded now gets the look from the composed archive
        snprintf(line, sizeof line, "Live: %s %s: %s, levels %d-%d of the file (%s)", path.c_str(), done ? "painted" : "not painted", why.c_str(), first,
                 first + levels - 1, what.c_str());
        log_line(line);
    }
    return done;
}

// Every 30 frames: who is worn now, and whether a painted texture was loaded anew (a checkpoint, a costume change).
// Either wakes the worker, which sends the looks again; a texture loaded anew has its archive's look.
static unsigned frames = 0;
static void watch() {
    std::vector<std::pair<int, uint8_t>> now = shown_costumes();
    std::vector<std::pair<std::string, std::string>> paths; // key, path
    EnterCriticalSection(&liveLock);
    bool changed = now != worn;
    worn = now;
    for (const auto &s : shownLooks)
        paths.emplace_back(s.first, s.second.path);
    LeaveCriticalSection(&liveLock);
    for (const auto &p : paths) {
        void *resource;
        BYTE *object;
        std::string why;
        IDirect3DTexture9 *texture = loaded_texture(p.second, resource, object, why);
        if (resource)
            release_resource(resource);
        EnterCriticalSection(&liveLock);
        auto it = shownLooks.find(p.first);
        if (it != shownLooks.end() && it->second.texture != texture)
            shownLooks.erase(it), changed = true;
        LeaveCriticalSection(&liveLock);
    }
    std::vector<std::pair<std::string, ShownModel>> models;
    EnterCriticalSection(&liveLock);
    models.assign(shownModels.begin(), shownModels.end());
    LeaveCriticalSection(&liveLock);
    for (const auto &m : models) { // a model loaded anew (or gone): its archive's indices, sent again
        void *resource = loaded_resource(exe.modelDti, m.second.path.c_str());
        BYTE *r = (BYTE *)resource, *object = nullptr;
        if (resource && readable(r, kModelIndexObject + 4) && *(uintptr_t *)r == exe.modelVtable)
            object = *(BYTE **)(r + kModelIndexObject);
        IDirect3DIndexBuffer9 *now = readable(object, kIndexObjectBuffer + 4) ? *(IDirect3DIndexBuffer9 **)(object + kIndexObjectBuffer) : nullptr;
        if (resource)
            release_resource(resource);
        if (now != m.second.buffer) {
            EnterCriticalSection(&liveLock);
            shownModels.erase(m.first);
            LeaveCriticalSection(&liveLock);
            changed = true;
        }
    }
    if (changed)
        parts_live_wake();
}
void live_reset() {
    for (auto &r : retired.items)
        r.first->Release();
    retired.items.clear();
}

// Render thread, every frame (Present).
void live_frame(IDirect3DDevice9 *device) {
    if (!state)
        state = check(device) ? 1 : -1;
    if (state != 1)
        return;
    for (IDirect3DTexture9 *t : retired.tick())
        t->Release();
    LiveJob job;
    bool have = false, newBlink = false;
    EnterCriticalSection(&liveLock);
    if (!queue.empty())
        job = queue.front(), queue.pop_front(), have = true;
    if (blinkRequest)
        newBlink = true, blinkRequest = false;
    LiveJob wanted = newBlink ? blinkWanted : LiveJob();
    if (newBlink)
        blinkWanted = LiveJob();
    LeaveCriticalSection(&liveLock);
    if (blinkActive && (newBlink || (have && job.path == blink.path))) { // another texture chosen, or this one changed
        if (blinkShown)
            put(device, blink.path, *blink.tex, "blink end", true);
        blinkActive = false, blink = LiveJob();
    }
    if (newBlink && wanted.tex && wanted.lit)
        blink = wanted, blinkFrame = 0, blinkShown = false, blinkActive = true;
    if (!modelState)
        modelState = check_models(device) ? 1 : -1;
    LiveModelJob model;
    bool haveModel = false;
    EnterCriticalSection(&liveLock);
    if (modelState == 1 && !modelQueue.empty())
        model = modelQueue.front(), modelQueue.pop_front(), haveModel = true;
    LeaveCriticalSection(&liveLock);
    if (haveModel)
        if (IDirect3DIndexBuffer9 *buffer = put_model(model)) {
            EnterCriticalSection(&liveLock);
            shownModels[lower(model.path)] = ShownModel{buffer, model.key, model.path};
            LeaveCriticalSection(&liveLock);
        }
    if (have && job.tex) {
        IDirect3DTexture9 *texture = nullptr;
        if (put(device, job.path, *job.tex, job.what, false, &texture)) {
            EnterCriticalSection(&liveLock);
            shownLooks[lower(job.path)] = Shown{texture, job.key, job.path};
            LeaveCriticalSection(&liveLock);
        }
    }
    if (++frames % 30 == 0)
        watch();
    if (blinkActive) { // the lit look every other step, then the texture as it is
        bool lit = blink_lit(blinkFrame);
        if (blink_done(blinkFrame))
            put(device, blink.path, *blink.tex, "blink end", true), blinkActive = false;
        else if (lit != blinkShown && !put(device, blink.path, lit ? *blink.lit : *blink.tex, "blink", true))
            blinkActive = false; // not loaded: nothing to show
        if (!blinkActive)
            blink = LiveJob(); // two full copies of the texture: not kept
        blinkShown = lit, blinkFrame++;
    }
}
