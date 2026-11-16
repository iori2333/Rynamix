// Core data structures shared by the viewer.
//
// The numbers here are transcribed from Dynamix 3.20.01's IL2CPP metadata and
// disassembly (see docs/gameplay.md). Each constant names the field it came
// from so the code stays traceable to the original.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace dnx {

// ---------------------------------------------------------------------------
// Chart data
// ---------------------------------------------------------------------------

enum class NoteType : int {
    Tap   = 0,  // CMapNoteAsset.m_type
    Hold  = 1,
    Chain = 2,  // chain head
    ChainSeg = 3,
};

// EMapPlayRegionType
enum class RegionType : int {
    Pad   = 0,
    Mixer = 1,
    Piano = 2,
};

// EMapLevelName
enum class LevelName : int {
    Basic = 0, Normal = 1, Hard = 2, Mega = 3, Giga = 4, Tera = 5, WaveTest = 6,
};

const char* levelNameStr(LevelName l);

// One note, mirroring CMapNoteAsset.
struct Note {
    int      id = 0;
    NoteType type = NoteType::Tap;
    float    time = 0;      // m_time, in BARS (not seconds)
    float    position = 0;  // m_position, lateral, continuous
    float    width = 0;     // m_width
    int      subId = -1;
};

// Mirrors CMapAsset.
struct Chart {
    std::string songId;     // m_mapID
    std::string mapId;
    float       barPerMin = 0;   // m_barPerMin == BPM / 4
    float       timeOffset = 0;  // m_timeOffset (seconds)
    RegionType  leftRegion = RegionType::Pad;
    RegionType  rightRegion = RegionType::Pad;

    std::vector<Note> notes;
    std::vector<Note> notesLeft;   // m_notesLeft
    std::vector<Note> notesRight;  // m_notesRight

    // Metadata joined from song.json (not part of CMapAsset).
    std::string songName;
    std::string author;
    std::string difficulty;
    int         level = 0;
    float       bpm = 0;

    float barDurationSeconds() const {
        return barPerMin > 0.f ? 60.f / barPerMin : 0.f;
    }
    float lastNoteTime() const {
        float m = 0;
        for (auto& n : notes) m = n.time > m ? n.time : m;
        for (auto& n : notesLeft) m = n.time > m ? n.time : m;
        for (auto& n : notesRight) m = n.time > m ? n.time : m;
        return m;
    }
};

// ---------------------------------------------------------------------------
// Judgement windows
//
// CMapPlayer.<load>d__105::MoveNext writes three static floats based on the
// chart's CSongList.MapData.LevelName. The values are in BARS, so the real
// tolerance in seconds shrinks as BPM rises:  window_seconds = bars * 240 / BPM
// ---------------------------------------------------------------------------
struct JudgeWindows {
    float perfect = 0.0390625f;
    float good    = 0.1015625f;
    float miss    = 0.15625f;

    static JudgeWindows forLevel(LevelName lv) {
        JudgeWindows w;
        switch (lv) {
            case LevelName::Basic:
                w.perfect = 0.0625f;   w.good = 0.125f;     w.miss = 0.15625f;
                break;
            case LevelName::Normal:
                w.perfect = 0.0390625f; w.good = 0.125f;    w.miss = 0.15625f;
                break;
            default: // HARD / MEGA / GIGA share one table
                w.perfect = 0.0390625f; w.good = 0.1015625f; w.miss = 0.15625f;
                break;
        }
        return w;
    }
    // Seconds for a given bar rate.
    float perfectSec(float barPerMin) const { return perfect * 60.f / barPerMin; }
    float goodSec(float barPerMin) const    { return good    * 60.f / barPerMin; }
    float missSec(float barPerMin) const    { return miss    * 60.f / barPerMin; }
};

// ---------------------------------------------------------------------------
// Scoring
//
// CMapPlayer::set_m_score @ 0x1454710, three independent terms:
//   score = (perfect*920000 + good*552000 + comboPeak*80000) / totalNotes
// ---------------------------------------------------------------------------
struct Score {
    static constexpr int kPerfectWeight = 920000;
    static constexpr int kGoodWeight    = 552000;
    static constexpr int kComboWeight   = 80000;
    // Full-perfect, full-combo = 1,000,000. Full-good, full-combo = 632,000.

    int perfect = 0, good = 0, miss = 0, comboPeak = 0, total = 0;

    int value() const {
        if (total <= 0) return 0;
        return (perfect * kPerfectWeight + good * kGoodWeight +
                comboPeak * kComboWeight) / total;
    }
    // CGameSetting::getGrade @ 0x136b2bc
    char grade() const {
        int s = value();
        if (s > 999999) return 'O';
        if (s > 980000) return 'Y';
        if (s > 950000) return 'X';
        if (s > 900000) return 'S';
        if (s > 800000) return 'A';
        if (s > 700000) return 'B';
        if (s > 600000) return 'C';
        if (s > 500000) return 'D';
        if (s > 400000) return 'E';
        return 'F';
    }
};

// ---------------------------------------------------------------------------
// Track geometry
//
// CNoteMovement.noteSetTime @ 0x146de74 drives the on-screen path. The endpoints
// and speeds are serialized on the prefabs (see docs/layout.md):
//
//   Pad / Mixer : start (0,0)   end (850,0)   exit (980,0)    enter 1.79 exit 1.5
//   PadHold     : start (0,0)   end (0,-850)  exit (0,-980)   enter 1.79 exit 1.5
//   Piano*      : start (0,550) end (0,-400)  exit (0,-550)   enter 2.00 exit 1.5
//
// Lateral placement is separate and exact:
//     x = m_position * 144 - 360          (CN_PadNormal.set_m_noteAsset)
//     width = m_width * 144 + 80          (three-slice sprite, caps are 40 px)
// ---------------------------------------------------------------------------
struct TrackGeometry {
    // Serialized CNoteMovement values.
    float startX = 0.f, startY = 0.f;
    float endX = 0.f,   endY = 0.f;
    float exitX = 0.f,  exitY = 0.f;
    float enterSpeed = 2.0f;
    float exitSpeed = 1.5f;
    int   accel = 0;
    RegionType region = RegionType::Pad;

    // Travel is horizontal for Pad/Mixer (notes fly in from the side) and
    // vertical for Piano (notes fall).
    bool horizontal() const { return region != RegionType::Piano; }

    static TrackGeometry forRegion(RegionType r) {
        TrackGeometry g;
        g.region = r;
        switch (r) {
            case RegionType::Piano:
                // Prefab: start (0,550) end (0,-400) exit (0,-550)
                g.startY = 550.f; g.endY = -400.f; g.exitY = -550.f;
                g.enterSpeed = 2.0f; g.exitSpeed = 1.5f;
                break;
            case RegionType::Mixer:
            case RegionType::Pad:
            default:
                // Prefab: start (0,0) end (850,0) exit (980,0) -- travels along X.
                g.startX = 0.f; g.endX = 850.f; g.exitX = 980.f;
                g.enterSpeed = 1.79f; g.exitSpeed = 1.5f;
                break;
        }
        return g;
    }

    // Pad-hold notes fall from above onto the line.
    static TrackGeometry forHold(RegionType r) {
        TrackGeometry g;
        g.region = r;
        if (r == RegionType::Piano) {
            g.startY = 550.f; g.endY = -400.f; g.exitY = -550.f;
            g.enterSpeed = 2.0f;
        } else {
            // Prefab: start (0,0) end (0,-850) exit (0,-980) -- falls along Y.
            g.startY = 0.f; g.endY = -850.f; g.exitY = -980.f;
            g.enterSpeed = 1.79f;
        }
        g.exitSpeed = 1.5f;
        return g;
    }

    // noteSetTime: position at `now`, where `barTime = 60 / barPerMin`.
    // Returns world-space coordinates in the 1080-unit-tall play field.
    void at(double noteTime, double now, double barTime, float& x, float& y) const {
        double t;
        if (now + 0.5 * barTime < noteTime) {
            // Still approaching: enterT sweeps 0..1 over the entrance window,
            // and exitT parks at 0 until the note time passes.
            t = 1.0 + 0.5 * barTime * enterSpeed;
            double exitT = (now - noteTime) * exitSpeed;
            exitT = exitT < 0.0 ? 0.0 : (exitT > 1.0 ? 1.0 : exitT);
            x = (float)((startX + (endX - startX) * t) * (1.0 - exitT) + exitX * exitT);
            y = (float)((startY + (endY - startY) * t) * (1.0 - exitT) + exitY * exitT);
            return;
        }

        t = 1.0 - (noteTime - now) * enterSpeed;
        if (accel == 1) {
            t = 1.0 - std::sin(t * 3.14159265358979 * 0.5);
        } else if (accel == 2) {
            double s = 1.0 - std::sin(t * 3.14159265358979 * 0.5);
            t = s * s;
        }
        x = (float)(startX + (endX - startX) * t);
        y = (float)(startY + (endY - startY) * t);
    }
};

// ---------------------------------------------------------------------------
// Note placement (all from set_m_noteAsset, disassembly-verified)
//
// The three play regions disagree on what `m_position` means:
//
//   CN_PadNormal   @ 0x146F75C   pos -> *track axis* (Y)      x = pos*144 - 360
//   CN_MixerChain  @ 0x146E0F4   pos -> track axis (Y)        x = pos*144 - 360
//   CN_PianoNormal @ 0x1471200   pos -> lateral axis (X)      x = pos*W/5 - W/2
//
// (Pad and Mixer notes travel horizontally, so their *lateral* axis is the
// movement axis; the value above is what the sprite offset is written to.)
// Sprite length:
//   Pad    : m_width * 144 + 80   (two 40 px caps)
//   Mixer  : m_width * 72  - 20 - 40
//   Piano  : m_width * WIDTH/5 - 80
// ---------------------------------------------------------------------------
constexpr float kPadXScale   = 144.0f;
constexpr float kPadXOffset  = -360.0f;
constexpr float kPadCapW     = 40.0f;
constexpr float kMixerXScale = 72.0f;
constexpr float kPianoW      = 1500.0f;   // CMP_RegionPiano._WIDTH in level3

// min-length clamp lives here because <windows.h> defines max/min as macros and
// this header is pulled in from translation units that include SDL.
inline float atLeast(float value, float floor) {
    return value < floor ? floor : value;
}

inline float noteLateral(const Note& n, RegionType r) {
    if (r == RegionType::Piano)
        return n.position * (kPianoW / 5.0f) - kPianoW * 0.5f;
    return n.position * kPadXScale + kPadXOffset;
}

inline float noteLength(const Note& n, RegionType r) {
    switch (r) {
        case RegionType::Piano:
            return atLeast(n.width * (kPianoW / 5.0f) - 80.0f, 24.0f);
        case RegionType::Mixer:
            return atLeast(n.width * kMixerXScale - 60.0f, 24.0f);
        case RegionType::Pad:
        default:
            return atLeast(n.width * kPadXScale + kPadCapW * 2.0f, 24.0f);
    }
}

}
