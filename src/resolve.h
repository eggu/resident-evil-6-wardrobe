#pragma once
// Finds the game's code and data in the loaded BH6.exe, so 1.0.6 and 1.1.0 (different compiles) both work without an
// address table: functions, call sites and globals by byte signature, classes by their MT Framework name. The struct
// offsets Wardrobe reads stay literal in the signatures, so a build that moved a field fails here instead of being
// misread. The method is RE6 UI Speed Tweaks' (resolve.c). No windows.h: tests/test_resolve.cpp runs it on the host.
// Addresses named in comments elsewhere are 1.0.6's.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Without Core the mod stays off; another group turns only its own feature off.
enum class Group : uint8_t { Core, Textures, Models, Vertices, ShaderRows, NullGuard, Figures, Viewer, Reload, Chains, SceneCloth, TiedCloth, Wet, Count };
struct Addresses {
    uint32_t stageCostumes, preloadClass, createPlayer, loadResource, modelFlags, costumeVariant, setMaterial, release, gameInfo, mode, resourceManager,
        playerManager, renderer, textureObjectVtable, indexObjectVtable, keyHash, findShader, find64, bind, state, next, vertexBind, vertexNext,
        size7, size3, sizeNext, figureTable, letObjectsGo, loader, releaseGroup, notices, figureLeft, switchFigure, loadFigure, switchCall, loadCall, requestArchive, forgetResource,
        attachChain, bodyPose, placeJoints, bodySetModel, bodyKill, chainPair, chainWaits, wetJoints, afterMove;
    uint32_t modelDti, materialDti, textureDti, chainDti, chainCollisionDti, modelVtable, textureVtable;
    uint32_t timestamp;
    std::string missing[(int)Group::Count]; // what was not found, by group (empty: the feature is on)
    bool ok(Group g) const { return missing[(int)g].empty(); }
};
extern Addresses exe; // game.cpp; filled at start (main.cpp), before anything reads it

namespace resolve_detail {
// Function: one match, its start; the first five bytes may be another mod's jump (E9: RE6 Partner AI hooks
// createPlayer too, and MinHook chains them). Site: one match, its start. Dword and Call: one match, the dword at
// `offset` in it, or the target of the call whose rel32 is there. Field: a struct offset in use, at least one match.
enum class Kind : uint8_t { Function, Site, Dword, Call, Field };
struct Signature {
    Group group;
    const char *name, *pattern;
    Kind kind;
    uint8_t offset;
    uint32_t Addresses::*target;
};
static const Signature kSignatures[] = {
    {Group::Core, "stageCostumes", "83 ec 08 53 55 56 57 8b f9 8b 0d ?? ?? ?? ?? e8 ?? ?? ?? ?? 89 44 24 14 85 c0 75", Kind::Function, 0, &Addresses::stageCostumes},
    {Group::Core, "preloadClass", "83 ec 34 55 8b 6c 24 3c 56 57 33 ff 8b f1 89 7c 24 0c 83 fd 03", Kind::Function, 0, &Addresses::preloadClass},
    {Group::Core, "createPlayer", "a1 ?? ?? ?? ?? 53 8b 5c 24 08 55 56 8b f1 8b 48 20 69 c9 e4 3c 00 00", Kind::Function, 0, &Addresses::createPlayer},
    {Group::Core, "loadResource", "83 ec 40 53 55 56 57 6a 40 8b f1 8b 4c 24 5c 8d 44 24 14", Kind::Function, 0, &Addresses::loadResource},
    {Group::Core, "modelFlags", "51 53 55 56 8b f1 bd 10 00 00 00 57 8d be 10 02 00 00 8d 5d f1", Kind::Function, 0, &Addresses::modelFlags},
    {Group::Core, "costumeVariant", "8b 4c 24 08 56 8b 74 24 08 33 c0 eb ?? 8d 49 00 0f b6 14 85", Kind::Function, 0, &Addresses::costumeVariant},
    {Group::Core, "setMaterial", "56 8b f1 8b 8e 14 01 00 00 57 8b 7c 24 0c 3b cf 74 ?? 85 c9", Kind::Function, 0, &Addresses::setMaterial},
    {Group::Core, "release", "a1 ?? ?? ?? ?? 8b 10 51 8b c8 8b 42 38 ff d0 c3 56 8b f1", Kind::Function, 0, &Addresses::release},
    {Group::Core, "gameInfo", "8b 15 ?? ?? ?? ?? 83 ba 90 ec 04 00 00 75", Kind::Dword, 2, &Addresses::gameInfo},
    {Group::Core, "mode", "8b 15 ?? ?? ?? ?? 39 9a ac 00 00 00 75 ?? 8b 0d ?? ?? ?? ?? e8", Kind::Dword, 2, &Addresses::mode},
    {Group::Core, "resourceManager", "8b 0d ?? ?? ?? ?? 8b 11 8b 52 30 83 c4 18", Kind::Dword, 2, &Addresses::resourceManager},
    {Group::Core, "playerManager", "8b 0d ?? ?? ?? ?? 0f b6 c0 83 f0 01 50 e8 ?? ?? ?? ?? 8b f8", Kind::Dword, 2, &Addresses::playerManager},
    {Group::Core, "renderer", "8d 71 54 bb 04 00 00 00 83 3e 00 75 ?? 8b 0d ?? ?? ?? ?? 8b 81 00 01 00 00", Kind::Dword, 15, &Addresses::renderer},
    {Group::Core, "preload arguments, class id", "0f b7 4c 24 48 0f b6 54 24 4c 8b c5 c1 e0 10 0b c1 c1 e0 08", Kind::Field, 0, nullptr},
    {Group::Core, "class id of a slot", "8b d5 81 ca 00 00 01 00 0f b6 c0 c1 e2 08 0b d0 52", Kind::Field, 0, nullptr},
    {Group::Core, "loaded only flag", "8b 44 24 5c 84 c0 79 ??", Kind::Field, 0, nullptr},
    {Group::Core, "PartsDisp bits", "23 b4 82 34 01 00 00", Kind::Field, 0, nullptr},
    {Group::Core, "hand groups", "23 84 97 34 01 00 00", Kind::Field, 0, nullptr},
    {Group::Core, "model draw flag", "f7 87 28 01 00 00 00 00 00 80", Kind::Field, 0, nullptr},
    {Group::Core, "model flag set", "81 8e 28 01 00 00 00 00 00 80", Kind::Field, 0, nullptr},
    {Group::Core, "material variation", "83 ec 20 55 8b 6c 24 28 56 57 8b 7c 24 34", Kind::Field, 0, nullptr},
    {Group::Core, "campaign slot", "83 b9 ac 00 00 00 00 0f be 6f 09 75 ?? 80 b9 b2 00 00 00 00", Kind::Field, 0, nullptr},
    {Group::Core, "player slots", "8b 44 24 04 83 f8 08 72 ?? 33 c0 6b c0 70 8d 84 08 e4 35 00 00", Kind::Field, 0, nullptr},
    {Group::Core, "player slots of cGameInfo", "8d 8c 38 98 f7 03 00", Kind::Field, 0, nullptr},
    {Group::Core, "preload reads a slot", "0f b6 30 0f b6 58 01", Kind::Field, 0, nullptr},
    {Group::Core, "cGameInfo slot size", "69 c0 e4 3c 00 00", Kind::Field, 0, nullptr},
    {Group::Core, "player list", "8b 44 81 24 c2 04 00", Kind::Field, 0, nullptr},
    {Group::Textures, "texture at +0xd4", "89 99 d4 00 00 00", Kind::Field, 0, nullptr},
    {Group::Textures, "texture drawn from +0xd4", "8b a8 d4 00 00 00", Kind::Field, 0, nullptr},
    {Group::Textures, "Direct3D texture at +0x34", "89 4e 34 83 7e 10 02", Kind::Field, 0, nullptr},
    {Group::Textures, "texture object", "c7 06 ?? ?? ?? ?? f7 c2 00 0f 00 00 74", Kind::Dword, 2, &Addresses::textureObjectVtable},
    {Group::Models, "vertex count at +0x90", "89 96 90 00 00 00", Kind::Field, 0, nullptr},
    {Group::Models, "vertex bytes at +0xa0", "89 86 a0 00 00 00", Kind::Field, 0, nullptr},
    {Group::Models, "index buffer at +0xa4", "89 86 a4 00 00 00", Kind::Field, 0, nullptr},
    {Group::Models, "index count at +0x94", "8b 8e 94 00 00 00", Kind::Field, 0, nullptr},
    {Group::Models, "Direct3D buffer at +0x20", "8d 71 20 8b 08 56 52 8b 51 6c", Kind::Field, 0, nullptr},
    {Group::Models, "index buffer object", "3d ?? ?? ?? ?? 83 c4 0c 68 ?? ?? ?? ?? 56 ff d1 50 8b cf e8 ?? ?? ?? ?? 5f 5e 5d 5b c2 08 00 cc 8b 44 24 08 56 50 8b f1 e8 ?? ?? ?? ?? 8b 4c 24 10 8b 54 24 08 51 52 8b ce c7 06", Kind::Dword, 59, &Addresses::indexObjectVtable},
    {Group::Vertices, "vertex buffer at +0xa8", "89 86 a8 00 00 00", Kind::Field, 0, nullptr},
    {Group::Vertices, "Direct3D vertex buffer at +0x20", "8d 77 20 56 51 8b 4c 24 28 6a 00 53 8b ea 8b 10 8b 52 68", Kind::Field, 0, nullptr},
    {Group::ShaderRows, "keyHash", "8b 44 24 0c 56 8b 74 24 0c c1 ee 02 33 d2 85 f6 74 ?? 53 57", Kind::Function, 0, &Addresses::keyHash},
    {Group::ShaderRows, "findShader", "53 8b 5c 24 08 56 8b f1 8b 8e 24 42 0a 00 33 c0 85 c9 74", Kind::Function, 0, &Addresses::findShader},
    {Group::ShaderRows, "find64", "53 8b 5c 24 0c 55 8b 6c 24 0c 56 8b f1 8b 8e 04 31 0a 00", Kind::Function, 0, &Addresses::find64},
    {Group::NullGuard, "bind", "8b 50 34 8b 4d 00 8b 81 04 01 00 00", Kind::Site, 0, &Addresses::bind},
    {Group::NullGuard, "state", "8b 4c 24 20 80 b9 95 00 00 00 00", Kind::Site, 0, &Addresses::state},
    {Group::NullGuard, "next", "8b 4c 24 10 8b 51 0c 8b 44 24 14", Kind::Site, 0, &Addresses::next},
    {Group::NullGuard, "vertexBind", "8b 50 34 8b 4d 00 8b 89 04 01 00 00", Kind::Site, 0, &Addresses::vertexBind},
    {Group::NullGuard, "vertexNext", "8b 94 9f 18 01 00 00 8b 4c 24 10", Kind::Site, 0, &Addresses::vertexNext},
    {Group::NullGuard, "size7", "8b 44 87 0c 0f b7 48 20 89 4c 24 30 b9 ff 3f 00 00", Kind::Site, 0, &Addresses::size7},
    {Group::NullGuard, "size3", "8b 44 87 0c 0f b7 48 20 89 4c 24 30 f3 0f 10 05", Kind::Site, 0, &Addresses::size3},
    {Group::NullGuard, "sizeNext", "8b 4c 24 18 8b 44 24 10 8b 50 0c", Kind::Site, 0, &Addresses::sizeNext},
    {Group::Figures, "figure table", "be ?? ?? ?? ?? 66 39 05 ?? ?? ?? ?? 73 ?? 57 8d 49 00", Kind::Dword, 1, &Addresses::figureTable},
    {Group::Figures, "figure table rows", "0f b7 06 0f b7 4e 02 0f b7 56 04 0f b7 7e 06 83 c6 08", Kind::Field, 0, nullptr},
    {Group::Viewer, "letObjectsGo", "e8 ?? ?? ?? ?? 8b 0d ?? ?? ?? ?? 6a 07 e8 ?? ?? ?? ?? 8b 86 40 02 00 00 8b 0d ?? ?? ?? ?? 50 e8 ?? ?? ?? ??", Kind::Call, 1, &Addresses::letObjectsGo},
    {Group::Viewer, "loader", "e8 ?? ?? ?? ?? 8b 0d ?? ?? ?? ?? 6a 07 e8 ?? ?? ?? ?? 8b 86 40 02 00 00 8b 0d ?? ?? ?? ?? 50 e8 ?? ?? ?? ??", Kind::Dword, 7, &Addresses::loader},
    {Group::Viewer, "releaseGroup", "e8 ?? ?? ?? ?? 8b 0d ?? ?? ?? ?? 6a 07 e8 ?? ?? ?? ?? 8b 86 40 02 00 00 8b 0d ?? ?? ?? ?? 50 e8 ?? ?? ?? ??", Kind::Call, 14, &Addresses::releaseGroup},
    {Group::Viewer, "notices", "e8 ?? ?? ?? ?? 8b 0d ?? ?? ?? ?? 6a 07 e8 ?? ?? ?? ?? 8b 86 40 02 00 00 8b 0d ?? ?? ?? ?? 50 e8 ?? ?? ?? ??", Kind::Dword, 26, &Addresses::notices},
    {Group::Viewer, "figureLeft", "e8 ?? ?? ?? ?? 8b 0d ?? ?? ?? ?? 6a 07 e8 ?? ?? ?? ?? 8b 86 40 02 00 00 8b 0d ?? ?? ?? ?? 50 e8 ?? ?? ?? ??", Kind::Call, 32, &Addresses::figureLeft},
    {Group::Viewer, "switchFigure", "53 55 56 8b f1 8b ae 44 02 00 00 32 db 83 be 50 02 00 00 00", Kind::Function, 0, &Addresses::switchFigure},
    {Group::Viewer, "loadFigure", "51 53 55 56 6a 07 8b d9 c7 44 24 10 00 00 00 00 e8 ?? ?? ?? ?? 8b 6c 24 14", Kind::Function, 0, &Addresses::loadFigure},
    {Group::Viewer, "switchCall", "e8 ?? ?? ?? ?? 8b ce 84 c0 74 ?? 68 e7 00 00 00", Kind::Site, 0, &Addresses::switchCall},
    {Group::Viewer, "loadCall", "e8 ?? ?? ?? ?? 0f 57 c0 fe 46 38 f3 0f 11 46 58", Kind::Site, 0, &Addresses::loadCall},
    {Group::Viewer, "viewer timer and spin", "0f 2f a6 94 02 00 00 72 ?? f3 0f 10 86 78 02 00 00", Kind::Field, 0, nullptr},
    {Group::Reload, "requestArchive", "53 55 8b 6c 24 0c 8b d9 85 ed 0f 84 ?? ?? ?? ?? 56 33 f6 55 56 8b cb", Kind::Function, 0, &Addresses::requestArchive},
    {Group::Reload, "forgetResource", "ff 4f 48 75 0c 6a 00 57 8b ce e8 ?? ?? ?? ?? b3 01", Kind::Call, 11, &Addresses::forgetResource},
    {Group::Reload, "archive group in use", "8b 83 b0 04 03 00 8d 04 80 8b 8c 83 04 04 03 00 8d b4 83 fc 03 03 00", Kind::Field, 0, nullptr},
    {Group::Reload, "archive entries of a group", "8b 91 b0 04 03 00 8d 14 92 8b 94 91 0c 04 03 00 8b 14 82 c7 42 0c 00 00 00 00", Kind::Field, 0, nullptr},
    {Group::Reload, "archive entry kept", "83 7e 0c 00 75 07 c7 46 0c 03 00 00 00", Kind::Field, 0, nullptr},
    {Group::Reload, "archive entry loaded", "8b 4e 08 85 c9 74 ?? 8b 41 50 c1 e8 04 a8 01 74", Kind::Field, 0, nullptr},
    {Group::Reload, "archive entry to load", "c7 47 08 00 00 00 00 89 4f 0c 89 57 10", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "attachChain", "56 57 8b f9 8b 07 8b 50 48 ff d2 8b 07 8b 50 4c 8b cf ff d2 6a 00 b9 ?? ?? ?? ?? e8 ?? ?? ?? ?? 8b f0 85 f6 75 05 5f 5e c2 04 00", Kind::Function, 0, &Addresses::attachChain},
    {Group::SceneCloth, "bodyPose", "56 8b f1 8b 8e 28 3c 00 00 85 c9 74 14 e8 ?? ?? ?? ?? 84 c0 74 0b 8b 8e 28 3c 00 00 e8 ?? ?? ?? ?? 8b ce 5e e9", Kind::Function, 0, &Addresses::bodyPose},
    {Group::SceneCloth, "placeJoints", "85 c9 74 14 e8 ?? ?? ?? ?? 84 c0 74 0b 8b 8e 28 3c 00 00 e8 ?? ?? ?? ?? 8b ce 5e e9 ?? ?? ?? ??", Kind::Call, 28, &Addresses::placeJoints},
    {Group::SceneCloth, "bodySetModel", "8b 44 24 04 56 50 8b f1 e8 ?? ?? ?? ?? c6 86 d4 3b 00 00 00 5e c2 04 00", Kind::Function, 0, &Addresses::bodySetModel},
    {Group::SceneCloth, "bodyKill", "56 8b f1 e8 ?? ?? ?? ?? 8b 8e 28 3c 00 00 85 c9 74 12 8b 01 8b 10 6a 01 ff d2 c7 86 28 3c 00 00 00 00 00 00 5e c3", Kind::Function, 0, &Addresses::bodyKill},
    {Group::SceneCloth, "chain: steps to make up", "8b 86 b8 00 00 00 d9 86 34 02 00 00", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: solved", "c6 86 85 00 00 00 00 85 c0 74 ?? 8b 16 50 8b 42 64", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: restart, switch", "8a 86 30 03 00 00 3c 01 75 14 8b 06 8b 50 48 6a 00 8b ce ff d2 c6 86 30 03 00 00 02", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: let go", "81 60 10 ff df ff ff 8b 8e a4 31 00 00 8b 01 8b 50 3c ff d2", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: parent", "8b 4c 24 08 89 4e 64 5e c2 04 00", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: steps of any length", "a8 10 74 05 0f 28 c1 eb 08 f3 0f 10 86 8c 00 00 00 83 be b8 00 00 00 00", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: carried along", "80 be 35 03 00 00 00 74 ?? 8b 4c 24 3c 81 c1 c0 00 00 00 51 8d 86 f0 02 00 00 50 8b ce e8", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "chain: a group's gravity", "f3 0f 59 57 30 f3 0f 11 94 24 ?? ?? 00 00 f3 0f 10 57 34 f3 0f 59 d0 f3 0f 11 94 24 ?? ?? 00 00 f3 0f 10 57 38 f3 0f 59 d0", Kind::Field, 0, nullptr},
    {Group::SceneCloth, "joint of an id", "8b 91 98 03 00 00 25 ff 00 00 00 0f b6 04 02 3b 81 90 03 00 00 73 ?? 8d 04 80 c1 e0 05 03 81 94 03 00 00", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chainPair", "53 55 56 8b f1 8b 6e 0c 57 8b 7c 24 14 4d 33 db 8b 46 60 0f 57 c0 8d 14 98 8b 02 0f 2f 40 10 73 ?? 0f b6 48 0e", Kind::Function, 0, &Addresses::chainPair},
    {Group::TiedCloth, "chainWaits", "81 ec 10 01 00 00 55 8b e9 8b 45 00 8b 50 6c 56 89 6c 24 08 ff d2 8b f0 89 74 24 0c 85 f6 0f 84 ?? ?? ?? ?? 53 57 bb 01 00 00 00 33 ff 88 9e 49 0e 00 00", Kind::Function, 0, &Addresses::chainWaits},
    {Group::TiedCloth, "chain: groups", "8b 85 b4 00 00 00 8b 34 b8 8b 46 0c 32 d2", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: a node's joint", "8b 48 60 8b 01 8b 40 04 8b 96 98 03 00 00 25 ff 00 00 00 0f b6 04 10 3d ff 00 00 00 74 ?? 8d 04 80 c1 e0 05 03 86 94 03 00 00", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: a node's place", "80 7e 0a 00 57 89 4c 24 0c 0f 85 ?? ?? ?? ?? f3 0f 10 86 a0 00 00 00", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: a group's marks", "8b 57 04 89 56 1c 8b 47 08 0f 57 c0 89 46 20 8b 4f 0c 89 4e 24 8b 57 10 89 56 28", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: lengths, body's size", "f3 0f 10 86 84 00 00 00 f3 0f 10 8e 80 00 00 00 f3 0f 10 96 88 00 00 00 8b 4f 5c 8b 57 60 f3 0f 59 c0 f3 0f 59 c9 f3 0f 58 c8 f3 0f 59 d2 f3 0f 58 ca f3 0f 51 c1 f3 0f 59 81 ec 02 00 00", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: what it lies on", "f6 47 1c 04 74 ?? 83 be bc 00 00 00 00 74 ?? 0f b6 86 aa 00 00 00", Kind::Field, 0, nullptr},
    {Group::TiedCloth, "chain: whose body that is", "8b 8f 14 46 00 00 89 b9 c0 00 00 00", Kind::Field, 0, nullptr},
    {Group::Wet, "wetJoints", "81 ec 94 00 00 00 53 56 8b f1 80 be ca 0e 00 00 00 57 75 05 e8 ?? ?? ?? ?? 8b ce e8 ?? ?? ?? ?? 8b 06 8b 90 0c 01 00 00 8b ce ff d2 8b 86 90 03 00 00", Kind::Function, 0, &Addresses::wetJoints},
    {Group::Wet, "afterMove", "51 56 8b f1 8b 06 8b 50 5c ff d2 83 be 14 03 00 00 00 0f 84 ?? ?? ?? ?? 53 55 8d ae 10 03 00 00", Kind::Function, 0, &Addresses::afterMove},
    {Group::Wet, "wet: an actor's hands", "81 c6 20 13 00 00 bf 02 00 00 00 8d 9b 00 00 00 00 8b 06 8b 50 40", Kind::Field, 0, nullptr},
    {Group::Wet, "wet: an actor's next hand", "81 c6 c0 0e 00 00 4f 75 ?? 5f 5e 5b c2 04 00", Kind::Field, 0, nullptr},
    {Group::Wet, "wet: zones", "83 be 34 2e 00 00 00 c7 44 24 4c 01 00 00 00", Kind::Field, 0, nullptr},
    {Group::Wet, "wet: a joint's id and amount", "0f b6 99 93 00 00 00 3b da 75 ?? f3 0f 10 8e 38 2e 00 00 09 ae 2c 01 00 00 f3 0f 59 c8 f3 0f 2c d1 0f b6 d2 25 00 ff ff ff 0b c2 89 81 9c 00 00 00", Kind::Field, 0, nullptr},
    {Group::Wet, "wet: a joint's parent", "0f b6 81 91 00 00 00 3d ff 00 00 00 74 ?? 8b 89 98 00 00 00 8d 04 80 c1 e0 05 03 81 94 03 00 00 c3", Kind::Field, 0, nullptr},
    {Group::Wet, "material: of a model", "8b 86 18 01 00 00 c1 ea 0c 81 e2 ff 0f 00 00 8b 0c 90", Kind::Field, 0, nullptr},
    {Group::Wet, "material: file and names", "8b 8e 14 01 00 00 57 8b 7c 24 0c 85 c9 74 ?? 8b 80 08 02 00 00 85 c0 74 ?? 8b 04 b8 8b 11 50 8b 42 44", Kind::Field, 0, nullptr},
    {Group::Wet, "material: rows", "8b 79 18 33 f6 81 e7 ff 01 00 00 76 ?? 8b 49 38 8b 6c 24 10 8b 01 8b d0 80 e2 0f 80 fa 01", Kind::Field, 0, nullptr},
    {Group::Wet, "material: numbers", "68 4c 21 2c 7b e8", Kind::Field, 0, nullptr},
    {Group::Wet, "material file: by name", "8b 56 68 8b 52 18 8b 7c 24 0c 83 c2 04 39 3a 74 ?? 41 83 c2 3c 3b c8", Kind::Field, 0, nullptr},
    {Group::Wet, "material file: rows", "8b 57 08 8b 47 18 8b 4f 34 52 25 ff 0f 00 00 50 51 8b ce e8", Kind::Field, 0, nullptr},
    {Group::Wet, "material file: maps", "8b 71 0c 57 85 f6 74 ?? 8b 51 14 8b 7c 24 0c 8d a4 24 00 00 00 00 8b 4a 04 85 c9 74 ?? 39 b9 d4 00 00 00 74 ?? 40 83 c2 4c", Kind::Field, 0, nullptr},
};
static const size_t kHookBytes = 5;

struct Pattern {
    std::vector<uint8_t> bytes, known;
    size_t key = 0; // where its rarest pair of known bytes is
};
inline Pattern parse(const char *text) {
    Pattern p;
    for (const char *c = text; *c; c += c[2] ? 3 : 2) {
        const char hex[3] = {c[0], c[1], 0};
        p.known.push_back(c[0] != '?');
        p.bytes.push_back(c[0] != '?' ? (uint8_t)strtoul(hex, nullptr, 16) : 0);
    }
    return p;
}
inline bool matches(const Pattern &p, const uint8_t *code, bool function) {
    for (size_t i = function && code[0] == 0xe9 ? kHookBytes : 0; i < p.bytes.size(); i++)
        if (p.known[i] && code[i] != p.bytes[i])
            return false;
    return true;
}
inline uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
inline unsigned pair_at(const uint8_t *p) { return p[0] | p[1] << 8; }
} // namespace resolve_detail

// `image`: the exe as laid out in memory, whose code names it `base`.
inline Addresses resolve_game(const uint8_t *image, uint32_t base) {
    using namespace resolve_detail;
    Addresses a{};
    const uint8_t *pe = image + u32(image + 0x3c);
    const uint32_t size = u32(pe + 24 + 56);
    a.timestamp = u32(pe + 8);
    const uint8_t *section = pe + 24 + (pe[20] | pe[21] << 8); // .text, then .rdata
    const uint32_t textAt = u32(section + 12), textSize = u32(section + 8), dataAt = u32(section + 40 + 12), dataSize = u32(section + 40 + 8);
    auto lost = [&](Group g, const std::string &name) {
        std::string &m = a.missing[(int)g];
        m += (m.empty() ? "" : ", ") + name;
    };
    if (textAt + textSize > size || dataAt + dataSize > size || textSize < 0x1000)
        return lost(Group::Core, "code section"), a;
    const uint8_t *text = image + textAt;

    // every signature in one pass over the code, each tried only where its rarest byte pair is
    std::vector<uint32_t> frequency(0x10000);
    for (uint32_t i = 0; i + 1 < textSize; i++)
        frequency[pair_at(text + i)]++;
    std::vector<Pattern> patterns;
    std::vector<std::vector<uint8_t>> byPair(0x10000);
    for (const Signature &s : kSignatures) {
        Pattern p = parse(s.pattern);
        uint32_t rarest = UINT32_MAX;
        for (size_t i = s.kind == Kind::Function ? kHookBytes : 0; i + 1 < p.bytes.size(); i++)
            if (p.known[i] && p.known[i + 1] && frequency[pair_at(&p.bytes[i])] < rarest)
                rarest = frequency[pair_at(&p.bytes[i])], p.key = i;
        byPair[pair_at(&p.bytes[p.key])].push_back((uint8_t)patterns.size());
        patterns.push_back(p);
    }
    std::vector<uint32_t> count(patterns.size()), first(patterns.size());
    for (uint32_t i = 0; i + 1 < textSize; i++)
        for (uint8_t n : byPair[pair_at(text + i)]) {
            const Pattern &p = patterns[n];
            if (i >= p.key && i - p.key + p.bytes.size() + 4 <= textSize && matches(p, text + i - p.key, kSignatures[n].kind == Kind::Function) && !count[n]++)
                first[n] = i - (uint32_t)p.key;
        }
    for (size_t n = 0; n < patterns.size(); n++) {
        const Signature &s = kSignatures[n];
        uint32_t value = base + textAt + first[n];
        if (s.kind == Kind::Dword)
            value = u32(text + first[n] + s.offset);
        else if (s.kind == Kind::Call)
            value += s.offset + 4 + u32(text + first[n] + s.offset);
        if (!count[n] || (s.kind != Kind::Field && (count[n] > 1 || value - base >= size)))
            lost(s.group, s.name);
        else if (s.target)
            a.*s.target = value;
    }

    // a class: its descriptor from its registration (push name; mov ecx, descriptor), its vtable from the slot at
    // +0x10 that holds its getter (mov eax, descriptor; ret)
    const struct {
        const char *name;
        uint32_t Addresses::*dti, Addresses::*vtable;
        Group group;
    } classes[] = {{"rModel", &Addresses::modelDti, &Addresses::modelVtable, Group::Core}, {"rMaterial", &Addresses::materialDti, nullptr, Group::Core},
                   {"rTexture", &Addresses::textureDti, &Addresses::textureVtable, Group::Core},
                   {"rCnsTinyChain", &Addresses::chainDti, nullptr, Group::Chains}, {"rChainCol", &Addresses::chainCollisionDti, nullptr, Group::Chains}};
    for (const auto &c : classes) {
        uint32_t dti = 0, getter = 0, vtable = 0;
        unsigned dtis = 0, vtables = 0;
        for (uint32_t i = 0; i + 10 <= textSize; i++)
            if (text[i] == 0x68 && text[i + 5] == 0xb9) {
                uint32_t name = u32(text + i + 1) - base, at = u32(text + i + 6);
                if (name < size - 32 && at - base < size && at != dti && !strcmp((const char *)image + name, c.name))
                    dti = at, dtis++;
            }
        for (uint32_t i = 0; dtis == 1 && i + 6 <= textSize && !getter; i++)
            if (text[i] == 0xb8 && text[i + 5] == 0xc3 && u32(text + i + 1) == dti)
                getter = base + textAt + i;
        for (uint32_t i = 0x10; getter && i + 4 <= dataSize; i += 4)
            if (u32(image + dataAt + i) == getter)
                vtable = base + dataAt + i - 0x10, vtables++;
        if (dtis != 1)
            lost(c.group, c.name);
        else
            a.*c.dti = dti;
        if (c.vtable && vtables != 1)
            lost(c.vtable == &Addresses::modelVtable ? Group::Models : Group::Textures, std::string(c.name) + " vtable");
        else if (c.vtable)
            a.*c.vtable = vtable;
    }
    // the guards jump inside one function
    if (a.ok(Group::NullGuard) && !(a.vertexBind < a.vertexNext && a.vertexNext < a.bind && a.bind < a.state && a.state < a.next && a.next < a.size7 &&
                                    a.size7 < a.size3 && a.size3 < a.sizeNext && a.sizeNext - a.vertexBind < 0x1000))
        lost(Group::NullGuard, "order");
    return a;
}
