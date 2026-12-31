#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>

namespace Mixers {

enum class GlyphId {
    MixerSliders,
    ChevronDown,
    ChevronUp,
    SettingsGear,
    Speaker,
    SpeakerMuted,
    Mic,
    MicMuted,
    Headset,
    BackArrow,
    PrevTrack,
    Play,
    Pause,
    NextTrack,
    Refresh,
    Warning,
    CloseX,
    InstallBox,
    Keyboard,
    Check
};

class Icons {
public:
    static QPixmap renderGlyph(GlyphId id, int size, const QColor& color);
    static QIcon glyphIcon(GlyphId id, int size, const QColor& color);
    static QPixmap renderMixersIcon(bool masterMuted, bool micMuted, const QColor& accent, int size = 64);
};

} // namespace Mixers
