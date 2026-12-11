#include "Font3D.h"
#include <algorithm>
#include <sstream>

namespace CoreEngine {

// 5x7 ASCII Bitmap Font definitions for characters 32 to 126
// Each character is 7 rows of 5-bit values (bit 4 is leftmost, bit 0 is rightmost)
static const uint8_t s_fontData[95][7] = {
    // 32 ' '
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    // 33 '!'
    { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 },
    // 34 '"'
    { 0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00 },
    // 35 '#'
    { 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A },
    // 36 '$'
    { 0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04 },
    // 37 '%'
    { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },
    // 38 '&'
    { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D },
    // 39 '\''
    { 0x0C, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 },
    // 40 '('
    { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 },
    // 41 ')'
    { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 },
    // 42 '*'
    { 0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00 },
    // 43 '+'
    { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 },
    // 44 ','
    { 0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08 },
    // 45 '-'
    { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 },
    // 46 '.'
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C },
    // 47 '/'
    { 0x01, 0x02, 0x04, 0x08, 0x10, 0x00, 0x00 },

    // 48 '0'
    { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E },
    // 49 '1'
    { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },
    // 50 '2'
    { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },
    // 51 '3'
    { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E },
    // 52 '4'
    { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },
    // 53 '5'
    { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
    // 54 '6'
    { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },
    // 55 '7'
    { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
    // 56 '8'
    { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
    // 57 '9'
    { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C },

    // 58 ':'
    { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 },
    // 59 ';'
    { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08 },
    // 60 '<'
    { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 },
    // 61 '='
    { 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00, 0x00 },
    // 62 '>'
    { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 },
    // 63 '?'
    { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 },
    // 64 '@'
    { 0x0E, 0x11, 0x01, 0x0D, 0x15, 0x15, 0x0E },

    // 65 'A'
    { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    // 66 'B'
    { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },
    // 67 'C'
    { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
    // 68 'D'
    { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C },
    // 69 'E'
    { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F },
    // 70 'F'
    { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },
    // 71 'G'
    { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F },
    // 72 'H'
    { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    // 73 'I'
    { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    // 74 'J'
    { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C },
    // 75 'K'
    { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },
    // 76 'L'
    { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },
    // 77 'M'
    { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 },
    // 78 'N'
    { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 },
    // 79 'O'
    { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    // 80 'P'
    { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 },
    // 81 'Q'
    { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D },
    // 82 'R'
    { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },
    // 83 'S'
    { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E },
    // 84 'T'
    { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    // 85 'U'
    { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    // 86 'V'
    { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    // 87 'W'
    { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A },
    // 88 'X'
    { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },
    // 89 'Y'
    { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 },
    // 90 'Z'
    { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },

    // 91 '['
    { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E },
    // 92 '\\'
    { 0x10, 0x08, 0x04, 0x02, 0x01, 0x00, 0x00 },
    // 93 ']'
    { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E },
    // 94 '^'
    { 0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00 },
    // 95 '_'
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F },
    // 96 '`'
    { 0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00 },

    // 97 'a'
    { 0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F },
    // 98 'b'
    { 0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E },
    // 99 'c'
    { 0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E },
    // 100 'd'
    { 0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F },
    // 101 'e'
    { 0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E },
    // 102 'f'
    { 0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08 },
    // 103 'g'
    { 0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E },
    // 104 'h'
    { 0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11 },
    // 105 'i'
    { 0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E },
    // 106 'j'
    { 0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C },
    // 107 'k'
    { 0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12 },
    // 108 'l'
    { 0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    // 109 'm'
    { 0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11 },
    // 110 'n'
    { 0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11 },
    // 111 'o'
    { 0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E },
    // 112 'p'
    { 0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10 },
    // 113 'q'
    { 0x00, 0x00, 0x0D, 0x13, 0x0F, 0x01, 0x01 },
    // 114 'r'
    { 0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10 },
    // 115 's'
    { 0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E },
    // 116 't'
    { 0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06 },
    // 117 'u'
    { 0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D },
    // 118 'v'
    { 0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    // 119 'w'
    { 0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A },
    // 120 'x'
    { 0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11 },
    // 121 'y'
    { 0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E },
    // 122 'z'
    { 0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F },

    // 123 '{'
    { 0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02 },
    // 124 '|'
    { 0x04, 0x04, 0x04, 0x00, 0x04, 0x04, 0x04 },
    // 125 '}'
    { 0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08 },
    // 126 '~'
    { 0x00, 0x09, 0x16, 0x00, 0x00, 0x00, 0x00 }
};

FontCaster3D::FontCaster3D() : m_glyphDepth(0.25f) {}

bool FontCaster3D::Initialize(float glyphDepth) {
    m_glyphDepth = glyphDepth;

    for (int i = 0; i < 128; ++i) {
        m_glyphCache[i].Clear();
        if (i >= 32 && i <= 126) {
            BuildGlyphMesh(static_cast<char>(i), s_fontData[i - 32], m_glyphDepth, m_glyphCache[i]);
        }
    }
    return true;
}

// Extrudes a 3D box with 6 faces and distinct normals for crisp directional lighting
void FontCaster3D::CastBox(
    float minX, float minY, float minZ,
    float maxX, float maxY, float maxZ,
    const DirectX::XMFLOAT4& color,
    MeshData3D& outMesh
) {
    uint32_t base = static_cast<uint32_t>(outMesh.vertices.size());

    // 24 vertices (4 per face with independent normals)
    Vertex3D v[24] = {
        // Front face (+Z)
        { { minX, minY, maxZ }, { 0.0f, 0.0f,  1.0f }, color },
        { { maxX, minY, maxZ }, { 0.0f, 0.0f,  1.0f }, color },
        { { maxX, maxY, maxZ }, { 0.0f, 0.0f,  1.0f }, color },
        { { minX, maxY, maxZ }, { 0.0f, 0.0f,  1.0f }, color },

        // Back face (-Z)
        { { maxX, minY, minZ }, { 0.0f, 0.0f, -1.0f }, color },
        { { minX, minY, minZ }, { 0.0f, 0.0f, -1.0f }, color },
        { { minX, maxY, minZ }, { 0.0f, 0.0f, -1.0f }, color },
        { { maxX, maxY, minZ }, { 0.0f, 0.0f, -1.0f }, color },

        // Left face (-X)
        { { minX, minY, minZ }, { -1.0f, 0.0f, 0.0f }, color },
        { { minX, minY, maxZ }, { -1.0f, 0.0f, 0.0f }, color },
        { { minX, maxY, maxZ }, { -1.0f, 0.0f, 0.0f }, color },
        { { minX, maxY, minZ }, { -1.0f, 0.0f, 0.0f }, color },

        // Right face (+X)
        { { maxX, minY, maxZ }, {  1.0f, 0.0f, 0.0f }, color },
        { { maxX, minY, minZ }, {  1.0f, 0.0f, 0.0f }, color },
        { { maxX, maxY, minZ }, {  1.0f, 0.0f, 0.0f }, color },
        { { maxX, maxY, maxZ }, {  1.0f, 0.0f, 0.0f }, color },

        // Top face (+Y)
        { { minX, maxY, maxZ }, { 0.0f,  1.0f, 0.0f }, color },
        { { maxX, maxY, maxZ }, { 0.0f,  1.0f, 0.0f }, color },
        { { maxX, maxY, minZ }, { 0.0f,  1.0f, 0.0f }, color },
        { { minX, maxY, minZ }, { 0.0f,  1.0f, 0.0f }, color },

        // Bottom face (-Y)
        { { minX, minY, minZ }, { 0.0f, -1.0f, 0.0f }, color },
        { { maxX, minY, minZ }, { 0.0f, -1.0f, 0.0f }, color },
        { { maxX, minY, maxZ }, { 0.0f, -1.0f, 0.0f }, color },
        { { minX, minY, maxZ }, { 0.0f, -1.0f, 0.0f }, color }
    };

    for (int i = 0; i < 24; ++i) {
        outMesh.vertices.push_back(v[i]);
    }

    uint32_t indices[36] = {
        base + 0,  base + 1,  base + 2,  base + 0,  base + 2,  base + 3,  // Front
        base + 4,  base + 5,  base + 6,  base + 4,  base + 6,  base + 7,  // Back
        base + 8,  base + 9,  base + 10, base + 8,  base + 10, base + 11, // Left
        base + 12, base + 13, base + 14, base + 12, base + 14, base + 15, // Right
        base + 16, base + 17, base + 18, base + 16, base + 18, base + 19, // Top
        base + 20, base + 21, base + 22, base + 20, base + 22, base + 23  // Bottom
    };

    outMesh.indices.insert(outMesh.indices.end(), std::begin(indices), std::end(indices));
}

void FontCaster3D::BuildGlyphMesh(char, const uint8_t rowBitmap[7], float depth, MeshData3D& outMesh) {
    const float pixelW = 0.20f;
    const float pixelH = 0.20f;
    const float halfD  = depth * 0.5f;
    const DirectX::XMFLOAT4 defaultColor = { 1.0f, 1.0f, 1.0f, 1.0f };

    // For each row (0 = top, 6 = bottom)
    for (int r = 0; r < 7; ++r) {
        uint8_t row = rowBitmap[r];
        int c = 0;
        while (c < 5) {
            // Check if bit (4 - c) is active
            if (row & (1 << (4 - c))) {
                int startCol = c;
                while (c < 5 && (row & (1 << (4 - c)))) {
                    c++;
                }
                int endCol = c - 1;

                // Merge contiguous pixels horizontally into a single 3D box
                float minX = startCol * pixelW;
                float maxX = (endCol + 1) * pixelW;
                float minY = (6 - r) * pixelH;
                float maxY = (7 - r) * pixelH;

                CastBox(minX, minY, -halfD, maxX, maxY, halfD, defaultColor, outMesh);
            } else {
                c++;
            }
        }
    }
}

void FontCaster3D::CastString(
    const std::string& text,
    float startX,
    float startY,
    float startZ,
    const DirectX::XMFLOAT4& color,
    float scale,
    MeshData3D& outMesh,
    float animTime,
    bool enableIdleAnim
) const {
    const float charAdvance = GetCharAdvance(scale);
    float currentX = startX;

    for (char ch : text) {
        if (ch == '\t') {
            currentX += charAdvance * 4.0f;
            continue;
        }

        uint8_t u = static_cast<uint8_t>(ch);
        if (u >= 32 && u <= 126) {
            const MeshData3D& templateMesh = m_glyphCache[u];
            uint32_t base = static_cast<uint32_t>(outMesh.vertices.size());

            // Per-character 3D idle wave & breathing animation
            float bobY = 0.0f;
            float depthOsc = 0.0f;
            if (enableIdleAnim) {
                float phase = (animTime * 2.8f) + (currentX * 0.45f) + (startY * 0.25f);
                bobY     = sinf(phase) * 0.065f * scale;
                depthOsc = cosf(phase * 0.85f) * 0.045f * scale;
            }

            // Transform template vertices to destination 3D position and scale
            for (const auto& v : templateMesh.vertices) {
                Vertex3D transformed;
                transformed.position.x = currentX + v.position.x * scale;
                transformed.position.y = startY   + v.position.y * scale + bobY;
                transformed.position.z = startZ   + v.position.z * scale + depthOsc;
                transformed.normal     = v.normal;
                transformed.color      = color;
                outMesh.vertices.push_back(transformed);
            }

            for (uint32_t idx : templateMesh.indices) {
                outMesh.indices.push_back(base + idx);
            }
        }

        currentX += charAdvance;
    }
}

float FontCaster3D::MeasureWidth(const std::string& text, float scale) const {
    const float charAdvance = GetCharAdvance(scale);
    float width = 0.0f;
    for (char ch : text) {
        if (ch == '\t') width += charAdvance * 4.0f;
        else width += charAdvance;
    }
    return width;
}

std::vector<std::string> FontCaster3D::WrapText(const std::string& text, float maxWidth, float scale) const {
    std::vector<std::string> result;
    if (text.empty()) {
        result.push_back("");
        return result;
    }

    const float charAdvance = GetCharAdvance(scale);
    int maxCharsPerLine = std::max(1, static_cast<int>(maxWidth / charAdvance));

    // First split by explicit newline '\n'
    std::stringstream ss(text);
    std::string paragraph;
    while (std::getline(ss, paragraph)) {
        if (paragraph.empty()) {
            result.push_back("");
            continue;
        }

        if (MeasureWidth(paragraph, scale) <= maxWidth) {
            result.push_back(paragraph);
            continue;
        }

        // Wrap words to fit within maxWidth
        std::stringstream wordStream(paragraph);
        std::string word;
        std::string currentLine;

        while (wordStream >> word) {
            if (currentLine.empty()) {
                // If a single word is wider than maxWidth, break it into chunks
                if (MeasureWidth(word, scale) > maxWidth) {
                    size_t pos = 0;
                    while (pos < word.length()) {
                        size_t chunkLen = std::min<size_t>(maxCharsPerLine, word.length() - pos);
                        result.push_back(word.substr(pos, chunkLen));
                        pos += chunkLen;
                    }
                } else {
                    currentLine = word;
                }
            } else {
                std::string testLine = currentLine + " " + word;
                if (MeasureWidth(testLine, scale) <= maxWidth) {
                    currentLine = testLine;
                } else {
                    result.push_back(currentLine);
                    if (MeasureWidth(word, scale) > maxWidth) {
                        size_t pos = 0;
                        while (pos < word.length()) {
                            size_t chunkLen = std::min<size_t>(maxCharsPerLine, word.length() - pos);
                            result.push_back(word.substr(pos, chunkLen));
                            pos += chunkLen;
                        }
                        currentLine.clear();
                    } else {
                        currentLine = word;
                    }
                }
            }
        }

        if (!currentLine.empty()) {
            result.push_back(currentLine);
        }
    }

    return result;
}

} // namespace CoreEngine
