#pragma once

#include <QString>

namespace Mixers {

inline constexpr const char* AppVersion = "3.2.1";
inline constexpr const char* AppName = "Mixers";
inline constexpr const char* AppOwner = "eduardoclemes1-tech";
inline constexpr const char* AppRepo = "mixers";

class AppLog {
public:
    static QString configDir();
    static QString logFilePath();
    static void logError(const QString& context, const QString& message);
    static void logInfo(const QString& context, const QString& message);
};

} // namespace Mixers
