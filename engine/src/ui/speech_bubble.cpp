#include <dangine/speech_bubble.h>

#include "render/render_util.h"

#include <algorithm>
#include <cmath>

namespace dangine {

bool projectToCanvas(const Camera& camera, const glm::vec4& rect, const glm::vec3& world, glm::vec2& out, float* depth) {
    const glm::vec4 viewPos = camera.view() * glm::vec4(world, 1.0f);
    const float along = -viewPos.z; // the camera looks down -Z in view space
    if (depth) *depth = along;
    const glm::vec2 centre{rect.x + rect.z * 0.5f, rect.y + rect.w * 0.5f};
    if (along <= (camera.ortho ? 0.0f : camera.nearPlane)) {
        glm::vec2 dir{viewPos.x, -viewPos.y}; // canvas y points down
        if (glm::dot(dir, dir) < 1e-8f) dir = {0.0f, 1.0f};
        out = centre + glm::normalize(dir) * (rect.z + rect.w) * 4.0f;
        return false;
    }
    const float aspect = rect.z / std::max(rect.w, 1.0f);
    const glm::vec4 clip = cameraProjection(camera, aspect) * viewPos;
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    out = {rect.x + (ndc.x * 0.5f + 0.5f) * rect.z, rect.y + (0.5f - ndc.y * 0.5f) * rect.w};
    return true;
}

std::vector<std::string> wrapText(std::string_view text, float maxWidth) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    const auto fits = [&](const std::string& s) { return textWidth(s) <= maxWidth; };
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t nl = std::min(text.find('\n', start), text.size());
        const std::string_view para = text.substr(start, nl - start);
        std::string cur;
        bool any = false;
        std::size_t i = 0;
        while (i < para.size()) {
            if (para[i] == ' ') {
                ++i;
                continue;
            }
            const std::size_t end = std::min(para.find(' ', i), para.size());
            std::string word(para.substr(i, end - i));
            i = end;
            const std::string joined = cur.empty() ? word : cur + " " + word;
            if (fits(joined)) {
                cur = joined;
                continue;
            }
            if (!cur.empty()) out.push_back(std::move(cur)), any = true;
            cur.clear();
            while (!fits(word)) { // a word wider than a line: split it between characters
                std::size_t n = 1;
                while (n < word.size() && fits(word.substr(0, n + 1))) ++n;
                out.push_back(word.substr(0, n)), any = true;
                word.erase(0, n);
            }
            cur = std::move(word);
        }
        if (!cur.empty() || !any) out.push_back(std::move(cur));
        start = nl + 1;
    }
    return out;
}

std::size_t BubbleLayout::characters() const {
    std::size_t n = 0;
    for (const std::string& l : lines) n += l.size();
    return n;
}

namespace {
constexpr float kGlyphHeight = 7.0f; // stb_easy_font capitals (descenders reach one or two lower)

bool offCanvas(glm::vec2 p, glm::vec2 canvas) { return p.x < 0.0f || p.y < 0.0f || p.x > canvas.x || p.y > canvas.y; }

// Clamps v into [lo, hi]; when the range is empty (box wider than the canvas), pins to lo.
float clampTo(float v, float lo, float hi) { return hi < lo ? lo : std::clamp(v, lo, hi); }
} // namespace

BubbleLayout layoutSpeechBubble(glm::vec2 anchor, std::string_view text, std::string_view name, glm::vec2 canvas,
                                const BubbleStyle& style, float raise) {
    BubbleLayout L;
    L.name = std::string(name);
    const float maxW = std::floor(std::max(24.0f, std::min(style.maxTextWidth, canvas.x * style.maxWidthFraction)));
    L.lines = wrapText(text, maxW);
    float innerW = L.name.empty() ? 0.0f : textWidth(L.name);
    for (const std::string& l : L.lines) innerW = std::max(innerW, textWidth(l));
    const int rows = static_cast<int>(L.lines.size()) + (L.name.empty() ? 0 : 1);
    const float pad = std::floor(style.padding);
    // Text glyphs end a pixel short of their advance: trim it so the padding looks even.
    L.boxSize.x = std::floor(std::max(innerW - 1.0f, 4.0f)) + 2.0f * pad + 2.0f;
    L.boxSize.y = std::floor(static_cast<float>(std::max(rows, 1) - 1) * style.lineHeight + kGlyphHeight) + 2.0f * pad + 2.0f;
    const glm::vec2 size = L.boxSize;
    anchor = glm::floor(anchor);
    const float m = style.margin, tail = std::floor(style.tailLength);

    if (!style.tail) { // a plain box whose bottom centre is the anchor
        const glm::vec2 want{std::floor(anchor.x - size.x * 0.5f), anchor.y - size.y - std::floor(raise)};
        L.boxPos = {clampTo(want.x, m, canvas.x - m - size.x), clampTo(want.y, m, canvas.y - m - size.y)};
        L.clamped = L.boxPos != want;
        return L;
    }

    // Which side the tail leaves from: toward an off-canvas anchor, else below the box (or above
    // it when there is no room for the box over the anchor).
    const bool off = offCanvas(anchor, canvas);
    if (off) {
        const float over[4] = {anchor.y - canvas.y, -anchor.y, -anchor.x, anchor.x - canvas.x}; // bottom top left right
        const BubbleSide sides[4] = {BubbleSide::Bottom, BubbleSide::Top, BubbleSide::Left, BubbleSide::Right};
        L.side = sides[std::max_element(over, over + 4) - over];
    } else {
        L.side = anchor.y - tail - std::floor(raise) - size.y < m ? BubbleSide::Top : BubbleSide::Bottom;
    }

    glm::vec2 want{std::floor(anchor.x - size.x * 0.5f), 0.0f};
    switch (L.side) {
    case BubbleSide::Top: want.y = anchor.y + tail + std::floor(raise); break;
    case BubbleSide::Left: want = {anchor.x + tail, std::floor(anchor.y - size.y * 0.5f)}; break;
    case BubbleSide::Right: want = {anchor.x - tail - size.x, std::floor(anchor.y - size.y * 0.5f)}; break;
    default: want.y = anchor.y - tail - std::floor(raise) - size.y; break;
    }
    // Keep the box on the canvas, leaving room for the tail on its side.
    const float l = m + (L.side == BubbleSide::Left ? tail : 0.0f), r = m + (L.side == BubbleSide::Right ? tail : 0.0f);
    const float t = m + (L.side == BubbleSide::Top ? tail : 0.0f), b = m + (L.side == BubbleSide::Bottom ? tail : 0.0f);
    L.boxPos = {clampTo(want.x, l, canvas.x - r - size.x), clampTo(want.y, t, canvas.y - b - size.y)};
    L.clamped = L.boxPos != want || off;

    // The tail's root: on the chosen edge, as near the anchor as the corners allow.
    const float halfW = std::floor(style.tailWidth * 0.5f), inset = 2.0f + halfW;
    const glm::vec2 lo = L.boxPos, hi = L.boxPos + size - 1.0f; // border pixels
    const bool vertical = L.side == BubbleSide::Bottom || L.side == BubbleSide::Top;
    if (vertical) {
        L.tailBase = {clampTo(anchor.x, lo.x + inset, hi.x - inset), L.side == BubbleSide::Bottom ? hi.y : lo.y};
    } else {
        L.tailBase = {L.side == BubbleSide::Right ? hi.x : lo.x, clampTo(anchor.y, lo.y + inset, hi.y - inset)};
    }
    if (!off && raise <= 0.0f) {
        L.tailTip = anchor;
    } else { // point toward the speaker, one tail length out (raised: a stub, not a long stalk)
        const glm::vec2 out = L.side == BubbleSide::Bottom ? glm::vec2(0, 1)
                              : L.side == BubbleSide::Top  ? glm::vec2(0, -1)
                              : L.side == BubbleSide::Left ? glm::vec2(-1, 0)
                                                           : glm::vec2(1, 0);
        const glm::vec2 lateral = vertical ? glm::vec2(1, 0) : glm::vec2(0, 1);
        const float slide = std::clamp(glm::dot(anchor - L.tailBase, lateral), -tail, tail);
        L.tailTip = L.tailBase + out * (tail + 1.0f) + lateral * std::floor(slide);
    }
    return L;
}

namespace {
glm::vec4 faded(glm::vec4 c, float alpha) { return {c.r, c.g, c.b, c.a * alpha}; }

// The box outline shape (cut corners optional) without overlapping rects, so translucent
// colours stay even.
void silhouette(const Canvas2D& r, float x, float y, float w, float h, bool cut, const glm::vec4& c) {
    if (!cut) {
        r.drawRect(x, y, w, h, c);
        return;
    }
    r.drawRect(x + 1, y, w - 2, 1, c);
    r.drawRect(x, y + 1, w, h - 2, c);
    r.drawRect(x + 1, y + h - 1, w - 2, 1, c);
}
} // namespace

void drawSpeechBubble(const Canvas2D& r, const BubbleLayout& L, const BubbleStyle& style, std::size_t visibleChars, float alpha) {
    if (alpha <= 0.0f) return;
    const float x = L.boxPos.x, y = L.boxPos.y, w = L.boxSize.x, h = L.boxSize.y;
    const glm::vec4 border = faded(style.border, alpha), fill = faded(style.fill, alpha);
    if (style.shadow.a > 0.0f) {
        const glm::vec4 sh = faded(style.shadow, alpha);
        r.drawRect(x + w, y + 2, 1, h - 2, sh); // right and bottom edges only: the box covers the rest
        r.drawRect(x + 2, y + h, w - 2, 1, sh);
    }
    silhouette(r, x, y, w, h, style.cutCorners, border);
    r.drawRect(x + 1, y + 1, w - 2, h - 2, fill);

    // Tail: rows (or columns) stepping from the box edge to the tip, narrowing; each row's ends are
    // border pixels joined to the previous row's, so the outline stays connected when it slants.
    if (L.side != BubbleSide::None) {
        const bool vertical = L.side == BubbleSide::Bottom || L.side == BubbleSide::Top;
        const float dirSign = L.side == BubbleSide::Bottom || L.side == BubbleSide::Right ? 1.0f : -1.0f;
        const float baseAlong = vertical ? L.tailBase.y : L.tailBase.x;
        const float baseAcross = vertical ? L.tailBase.x : L.tailBase.y;
        const float tipAcross = vertical ? L.tailTip.x : L.tailTip.y;
        const int len = static_cast<int>(std::abs((vertical ? L.tailTip.y : L.tailTip.x) - baseAlong));
        const auto span = [&](int i, float a0, float a1, const glm::vec4& c) { // across a0..a1 inclusive at row i
            if (a1 < a0) return;
            const float along = baseAlong + dirSign * static_cast<float>(i);
            if (vertical) r.drawRect(a0, along, a1 - a0 + 1, 1, c);
            else r.drawRect(along, a0, 1, a1 - a0 + 1, c);
        };
        const float halfW = std::floor(style.tailWidth * 0.5f);
        float prev0 = 0, prev1 = 0;
        for (int i = 0; i <= len; ++i) {
            const float s = len > 0 ? static_cast<float>(i) / static_cast<float>(len) : 1.0f;
            const float centre = baseAcross + (tipAcross - baseAcross) * s;
            const float hw = std::round(halfW * (1.0f - s));
            const float a0 = std::round(centre - hw), a1 = std::max(a0, std::round(centre + hw));
            if (i == 0) { // on the box's border: open it
                span(0, a0 + 1, a1 - 1, fill);
                span(0, a0, a0, border), span(0, a1, a1, border);
            } else if (i == len) {
                span(i, std::min(a0, prev0 + 1), std::max(a1, prev1 - 1), border);
            } else {
                const float l0 = std::min(a0, prev0 + 1), l1 = std::max(a0, prev0 - 1);
                const float r0 = std::min(a1, prev1 + 1), r1 = std::max(a1, prev1 - 1);
                span(i, l1 + 1, r0 - 1, fill);
                span(i, l0, l1, border), span(i, r0, r1, border);
            }
            prev0 = a0, prev1 = a1;
        }
    }

    float ty = y + 1 + std::floor(style.padding);
    const float tx = x + 1 + std::floor(style.padding);
    if (!L.name.empty()) {
        r.drawText(tx, ty, L.name, faded(style.name, alpha));
        ty += style.lineHeight;
    }
    std::size_t left = visibleChars;
    const glm::vec4 ink = faded(style.text, alpha);
    for (const std::string& line : L.lines) {
        if (left == 0) break;
        const std::size_t n = std::min(left, line.size());
        if (n > 0) r.drawText(tx, ty, std::string_view(line).substr(0, n), ink);
        left -= n;
        ty += style.lineHeight;
    }
}

} // namespace dangine
