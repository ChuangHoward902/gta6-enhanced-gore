// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// guttex.h: pictures of our own on the card, through the device the game itself draws with (plain Direct3D 12 on every launcher).
#pragma once
#include <d3d12.h>
#include <cstdint>
#include <cstring>

namespace guttex {
struct Image { uint32_t w = 0, h = 0, mips = 0; DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN; const uint8_t* data = nullptr; };  // the levels one after another, the finest first
constexpr uint32_t kMost = 40;
struct Upload {  // of all of them at once; everything but `made` can go once done() says so
    ID3D12Resource* made[kMost] = {};
    ID3D12Resource *from = nullptr, *back = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* room = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    volatile uint32_t* seen = nullptr;
    int step = 0;
    long said = 0;
};
constexpr uint32_t kMark = 0x5AFEC0DE;
inline uint32_t blockBytes(DXGI_FORMAT f) { return f == DXGI_FORMAT_BC1_UNORM || f == DXGI_FORMAT_BC1_UNORM_SRGB || f == DXGI_FORMAT_BC4_UNORM ? 8u : f == DXGI_FORMAT_BC5_UNORM || f == DXGI_FORMAT_BC3_UNORM || f == DXGI_FORMAT_BC3_UNORM_SRGB ? 16u : 0u; }
struct Level { uint32_t w, h, rows, row, pitch; };  // rows: of blocks, or of points; row: its bytes; pitch: in the buffer it's copied from
inline Level level(const Image& i, uint32_t m) {
    Level l{};
    const uint32_t b = blockBytes(i.format);
    l.w = i.w >> m ? i.w >> m : 1, l.h = i.h >> m ? i.h >> m : 1;
    l.rows = b ? (l.h + 3) / 4 : l.h, l.row = b ? (l.w + 3) / 4 * b : l.w * 4;
    l.pitch = (l.row + 255) & ~255u;
    return l;
}
inline bool start(ID3D12Device* dev, const Image* all, uint32_t n, Upload* u) {
    __try {
        uint64_t size = 0;
        if (n > kMost) return false;
        for (uint32_t k = 0; k < n; ++k)
            for (uint32_t m = 0; m < all[k].mips; ++m) { const Level l = level(all[k], m); size = ((size + 511) & ~511ull) + uint64_t(l.pitch) * l.rows; }
        size = ((size + 511) & ~511ull) + 512;  // the mark, at the end
        D3D12_HEAP_PROPERTIES heap = {};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD, heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC d = {};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, d.Width = size, d.Height = 1, d.DepthOrArraySize = d.MipLevels = 1, d.SampleDesc.Count = 1, d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        u->step = 1;
        if ((u->said = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&u->from))) < 0) return false;
        uint8_t* to = nullptr;
        if ((u->said = u->from->Map(0, nullptr, reinterpret_cast<void**>(&to))) < 0) return false;
        heap.Type = D3D12_HEAP_TYPE_READBACK, d.Width = 256;  // (larp has no signal on such a queue: a word that comes back tells that it's over)
        u->step = 2;
        if ((u->said = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&u->back))) < 0) return false;
        void* p = nullptr;
        if ((u->said = u->back->Map(0, nullptr, &p)) < 0) return false;
        u->seen = static_cast<volatile uint32_t*>(p), *u->seen = 0;
        D3D12_COMMAND_QUEUE_DESC q = {};
        q.Type = D3D12_COMMAND_LIST_TYPE_COPY;
        u->step = 3;
        if ((u->said = dev->CreateCommandQueue(&q, __uuidof(ID3D12CommandQueue), reinterpret_cast<void**>(&u->queue))) < 0) return false;
        if ((u->said = dev->CreateCommandAllocator(q.Type, __uuidof(ID3D12CommandAllocator), reinterpret_cast<void**>(&u->room))) < 0) return false;
        if ((u->said = dev->CreateCommandList(0, q.Type, u->room, nullptr, __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void**>(&u->list))) < 0) return false;
        uint64_t at = 0;
        for (uint32_t k = 0; k < n; ++k) {
            const Image& i = all[k];
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC t = {};
            t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, t.Width = i.w, t.Height = i.h, t.DepthOrArraySize = 1, t.MipLevels = UINT16(i.mips), t.Format = i.format, t.SampleDesc.Count = 1;
            u->step = 10 + int(k);
            if ((u->said = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&u->made[k]))) < 0) return false;
            const uint8_t* s = i.data;
            for (uint32_t m = 0; m < i.mips; ++m) {
                const Level l = level(i, m);
                at = (at + 511) & ~511ull;
                for (uint32_t r = 0; r < l.rows; ++r) memcpy(to + at + uint64_t(l.pitch) * r, s + uint64_t(l.row) * r, l.row);
                s += uint64_t(l.row) * l.rows;
                const bool blocks = blockBytes(i.format) != 0;
                D3D12_TEXTURE_COPY_LOCATION a = {}, b = {};
                a.pResource = u->made[k], a.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, a.SubresourceIndex = m;
                b.pResource = u->from, b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                b.PlacedFootprint.Offset = at;
                b.PlacedFootprint.Footprint = {i.format, blocks ? (l.w + 3) & ~3u : l.w, blocks ? (l.h + 3) & ~3u : l.h, 1, l.pitch};
                u->list->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr);
                at += uint64_t(l.pitch) * l.rows;
            }
        }
        at = size - 256;
        *reinterpret_cast<uint32_t*>(to + at) = kMark;
        u->list->CopyBufferRegion(u->back, 0, u->from, at, 4);
        u->step = 40;
        if ((u->said = u->list->Close()) < 0) return false;
        ID3D12CommandList* one = u->list;
        u->queue->ExecuteCommandLists(1, &one);
        u->step = 41;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { u->said = long(GetExceptionCode()); return false; }
}
inline bool done(const Upload& u) { return u.seen && *u.seen == kMark; }
inline void letGo(Upload* u) {  // some frames after done()
    __try {
        for (IUnknown** x : {reinterpret_cast<IUnknown**>(&u->list), reinterpret_cast<IUnknown**>(&u->room), reinterpret_cast<IUnknown**>(&u->queue), reinterpret_cast<IUnknown**>(&u->from), reinterpret_cast<IUnknown**>(&u->back)})
            if (*x) (*x)->Release(), *x = nullptr;
        u->seen = nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
inline bool view(ID3D12Device* dev, ID3D12Resource* r, const Image& i, uint64_t place) {
    __try {
        D3D12_SHADER_RESOURCE_VIEW_DESC d = {};
        d.Format = i.format, d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D, d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        d.Texture2D.MipLevels = i.mips;
        dev->CreateShaderResourceView(r, &d, D3D12_CPU_DESCRIPTOR_HANDLE{SIZE_T(place)});
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}  // namespace guttex
