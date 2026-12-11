#pragma once

#include <vector>
#include <string>
#include <DirectXMath.h>

namespace CoreEngine {

struct Vertex3D {
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT4 color;
};

struct MeshData3D {
    std::vector<Vertex3D> vertices;
    std::vector<uint32_t> indices;

    void Clear() {
        vertices.clear();
        indices.clear();
    }

    void Append(const MeshData3D& other) {
        uint32_t baseIndex = static_cast<uint32_t>(vertices.size());
        vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
        for (uint32_t idx : other.indices) {
            indices.push_back(baseIndex + idx);
        }
    }
};

class FontCaster3D {
public:
    FontCaster3D();
    ~FontCaster3D() = default;

    // Initialize 3D glyph templates (extruded meshes for ASCII 32..126)
    bool Initialize(float glyphDepth = 0.25f);

    // Cast a single line of text into 3D world space with optional idle wave animation
    void CastString(
        const std::string& text,
        float startX,
        float startY,
        float startZ,
        const DirectX::XMFLOAT4& color,
        float scale,
        MeshData3D& outMesh,
        float animTime = 0.0f,
        bool enableIdleAnim = true
    ) const;

    // Cast a 3D solid box (cursor, separator bars, accent bounding blocks)
    static void CastBox(
        float minX, float minY, float minZ,
        float maxX, float maxY, float maxZ,
        const DirectX::XMFLOAT4& color,
        MeshData3D& outMesh
    );

    // Measurement & Layout Helpers
    float MeasureWidth(const std::string& text, float scale) const;
    float GetCharAdvance(float scale) const { return 1.25f * scale; }
    float GetLineHeight(float scale) const { return 1.65f * scale; }
    float GetGlyphDepth() const { return m_glyphDepth; }

    // Dynamic word-wrapping helper: splits input text into lines that fit within maxWidth
    std::vector<std::string> WrapText(const std::string& text, float maxWidth, float scale) const;

private:
    float m_glyphDepth;
    MeshData3D m_glyphCache[128]; // Pre-built 3D mesh templates for ASCII characters

    void BuildGlyphMesh(char c, const uint8_t rowBitmap[7], float depth, MeshData3D& outMesh);
};

} // namespace CoreEngine
