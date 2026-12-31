#pragma once

#include <QString>

namespace Mixers {

struct MediaStateInfo {
    QString title;
    bool isPlaying = false;
};

class MediaInfoService {
public:
    static MediaStateInfo getCurrentMediaState();
    static void sendPlayPause();
    static void sendNext();
    static void sendPrevious();

private:
    static QString findActivePlayerService(bool* outIsPlaying = nullptr);
};

} // namespace Mixers
