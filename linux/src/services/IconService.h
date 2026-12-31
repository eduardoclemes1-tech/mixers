#pragma once

#include <QPixmap>
#include <QString>

namespace Mixers {

class IconService {
public:
    static QPixmap getAppIcon(const QString& appId, const QString& exePath, const QString& iconName, int size = 22);
    static void clearCache();
};

} // namespace Mixers
