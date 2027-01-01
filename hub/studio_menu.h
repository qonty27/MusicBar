#pragma once
#include "i18n.h"
#include "ui_theme.h"
#include "media_session.h"
#include "app_volume.h"
#include "../player_model.h"

namespace now_playing {
const media_session::Snapshot& MenuTrack();
const std::wstring& MenuAudio();
}

namespace kmenu {
struct StudioFrame {
    kui::Tok palette{};
    kui::Col start = 0, target = 0, accent = 0;
    unsigned version = 0;
    ULONGLONG changed = 0, sampled = 0;
    float level = 0, glow = 0;
    std::wstring title, artist;
    bool playing = false, motion = false;

    bool update(const Menu& m, ULONGLONG now, bool first = false) {
        const auto& song = now_playing::MenuTrack();
        bool art = first || song.artVersion != version;
        bool dirty = art || title != song.title || artist != song.artist || playing != song.playing;
        if (first)
            motion = !kui::MotionOff();
        sampled = now;
        if (dirty) {
            title = song.title;
            artist = song.artist;
            playing = song.playing;
        }
        if (art) {
            version = song.artVersion;
            target = kui::theme::accent(m.minimal);
            start = first || !motion ? target : accent;
            changed = now;
        }
        float phase = std::min(1.f, float(now - changed) / kui::theme::coverMs);
        auto next = kui::Mix(start, target, phase * phase * (3 - 2 * phase));
        dirty |= accent != next;
        accent = next;
        bool animate = motion && !m.minimal && playing;
        float peak =
            app_volume::MenuPeak(animate && m.pulse == 2 ? now_playing::MenuAudio() : std::wstring{});
        float signal = !animate       ? 0.f
                       : m.pulse == 1 ? .5f + .5f * std::sin(float(now % kui::theme::breathMs) *
                                                             (6.2831853f / kui::theme::breathMs))
                                      : std::sqrt(std::clamp(peak, 0.f, 1.f));
        level += (signal - level) * (signal > level ? .82f : .23f);
        float strength = m.minimal ? 0 : m.intensity * .01f * (.36f + .25f * level);
        if (first || std::abs(strength - glow) > .004f) {
            glow = strength;
            dirty = true;
        }
        palette = kui::theme::palette(m.minimal, accent);
        return dirty;
    }

    void wash(kui::Canvas& cv, float m, float w, float h, float radius, float amount) {
        // Blend inside the opaque plate only, leaving the premultiplied shadow intact.
        if (glow > 0 && cv.px) {
            GdiFlush();
            for (int y = cv.P(m + 1); y < cv.P(m + h - 1); ++y) {
                float dy = ((y + .5f) / cv.k - m - 27) / (h * 1.14f);
                for (int x = cv.P(m + 1); x < cv.P(m + w - 1); ++x) {
                    auto& p = cv.px[y * cv.w + x];
                    float dx = ((x + .5f) / cv.k - m - 33) / (w * 1.28f);
                    float a = (1 - dx * dx) * (1 - dy * dy);
                    if (a > 0 && (p >> 24) == 255)
                        p = kui::Mix(p, accent, glow * amount * a * a);
                }
            }
            cv.Ring(m, m, w, h, radius, 1, kui::XA(0xffffff, .08f));
        }
    }

    void header(kui::Canvas& cv, float m, float w, float h, float radius) {
        wash(cv, m, w, h, radius, 1.f);
        const auto& song = now_playing::MenuTrack();
        int n = song.artSize;
        const auto& pixels = song.art.pixels();
        if (n > 0 && pixels.size() >= size_t(n) * n) {
            kui::Canvas tile(cv.P(36), cv.P(36), cv.k);
            if (tile.px) {
                for (int y = 0; y < tile.h; y++)
                    for (int x = 0; x < tile.w; x++)
                        tile.px[y * tile.w + x] = pixels[(y * n / tile.h) * n + x * n / tile.w];
                cv.Stamp(tile, m + 15, m + 11, 6);
            }
        } else {
            cv.Box(m + 15, m + 11, 36, 36, 6, kui::XA(0xffffff, .08f));
            cv.Icon("volume", m + 24, m + 20, 18, palette.sub);
        }
        cv.Text(title.empty() ? L"MusicBar" : title, m + 62, m + 10, w - 108, 19, 13, 600, palette.fg);
        cv.Text(artist.empty() ? ui18::NoActiveTrack() : artist, m + 62, m + 29, w - 108, 17, 12, 400,
                palette.sub);
        for (int i = 0; i < 4; i++) {
            float height = playing ? (i == 1 ? 16.f : i == 2 ? 11.f : 6.f) : 4.f;
            cv.Box(m + w - 33 + i * 4, m + 29 - height / 2, 2, height, 1, palette.acc);
        }
        cv.Box(m + 16, m + 55, w - 32, 1, 0, palette.line);
    }
};
}
