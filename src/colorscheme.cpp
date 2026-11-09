#include "colorscheme.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace
{
constexpr auto AppearanceGroup = "org.freedesktop.appearance";
constexpr int PortalTimeoutMs = 1000;
const QColor FallbackAccent(0x3d, 0xae, 0xe9); // Breeze's default.

// Below this CAM16 chroma a seed has no real hue. Vibrant's chroma of 200 would
// otherwise turn a grey accent into a loud colour picked by measurement noise.
constexpr double MonochromeChroma = 8;

constexpr double Pi = std::numbers::pi;

double yFromLstar(double lstar)
{
    const double ft = (lstar + 16) / 116;
    const double cubed = ft * ft * ft;
    return 100 * (cubed > 216.0 / 24389 ? cubed : (116 * ft - 16) / (24389.0 / 27));
}

double linearized(double component)
{
    return 100 * (component <= 0.040449936 ? component / 12.92 : std::pow((component + 0.055) / 1.055, 2.4));
}

int delinearized(double value)
{
    const double c = std::clamp(value / 100, 0.0, 1.0);
    const double v = c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055;
    return std::clamp(int(std::lround(v * 255)), 0, 255);
}

double sanitizedHue(double degrees)
{
    const double wrapped = std::fmod(degrees, 360);
    return wrapped < 0 ? wrapped + 360 : wrapped;
}

/// CAM16 under Material's default viewing conditions.
struct Viewing {
    double n, aw, nbb, c, nc, z, fl, rgbD[3];

    Viewing()
    {
        const double wp[3] = {95.047, 100.0, 108.883};
        const double rW = wp[0] * 0.401288 + wp[1] * 0.650173 + wp[2] * -0.051461;
        const double gW = wp[0] * -0.250268 + wp[1] * 1.204414 + wp[2] * 0.045854;
        const double bW = wp[0] * -0.002079 + wp[1] * 0.048952 + wp[2] * 0.953127;
        const double la = 200.0 / Pi * yFromLstar(50) / 100;
        const double f = 1.0; // Surround 2.
        c = 0.69;
        nc = f;
        const double d = std::clamp(f * (1 - (1 / 3.6) * std::exp((-la - 42) / 92)), 0.0, 1.0);
        rgbD[0] = d * (100 / rW) + 1 - d;
        rgbD[1] = d * (100 / gW) + 1 - d;
        rgbD[2] = d * (100 / bW) + 1 - d;
        const double k = 1 / (5 * la + 1);
        const double k4 = k * k * k * k;
        const double k4F = 1 - k4;
        fl = k4 * la + 0.1 * k4F * k4F * std::cbrt(5 * la);
        n = yFromLstar(50) / wp[1];
        z = 1.48 + std::sqrt(n);
        nbb = 0.725 / std::pow(n, 0.2);
        const auto adapted = [this](double channel, double white) {
            const double x = std::pow(fl * channel * white / 100, 0.42);
            return 400 * x / (x + 27.13);
        };
        aw = (2 * adapted(rgbD[0], rW) + adapted(rgbD[1], gW) + 0.05 * adapted(rgbD[2], bW)) * nbb;
    }
};

const Viewing &viewing()
{
    static const Viewing conditions;
    return conditions;
}

struct HueChroma {
    double hue, chroma;
};

HueChroma camFrom(const QColor &color)
{
    const Viewing &vc = viewing();
    const double r = linearized(color.redF()), g = linearized(color.greenF()), b = linearized(color.blueF());
    const double x = 0.41233895 * r + 0.35762064 * g + 0.18051042 * b;
    const double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    const double z = 0.01932141 * r + 0.11916382 * g + 0.95034478 * b;
    const double cone[3] = {
        vc.rgbD[0] * (0.401288 * x + 0.650173 * y - 0.051461 * z),
        vc.rgbD[1] * (-0.250268 * x + 1.204414 * y + 0.045854 * z),
        vc.rgbD[2] * (-0.002079 * x + 0.048952 * y + 0.953127 * z),
    };
    double adapted[3];
    for (int i = 0; i < 3; ++i) {
        const double f = std::pow(vc.fl * std::abs(cone[i]) / 100, 0.42);
        adapted[i] = std::copysign(400 * f / (f + 27.13), cone[i]);
    }
    const double a = (11 * adapted[0] - 12 * adapted[1] + adapted[2]) / 11;
    const double bb = (adapted[0] + adapted[1] - 2 * adapted[2]) / 9;
    const double u = (20 * adapted[0] + 20 * adapted[1] + 21 * adapted[2]) / 20;
    const double p2 = (40 * adapted[0] + 20 * adapted[1] + adapted[2]) / 20;
    const double hue = sanitizedHue(std::atan2(bb, a) * 180 / Pi);
    const double j = 100 * std::pow(p2 * vc.nbb / vc.aw, vc.c * vc.z);
    const double huePrime = hue < 20.14 ? hue + 360 : hue;
    const double eHue = 0.25 * (std::cos(huePrime * Pi / 180 + 2) + 3.8);
    const double p1 = 50000.0 / 13 * eHue * vc.nc * vc.nbb;
    const double t = p1 * std::hypot(a, bb) / (u + 0.305);
    const double alpha = std::pow(t, 0.9) * std::pow(1.64 - std::pow(0.29, vc.n), 0.73);
    return {hue, alpha * std::sqrt(j / 100)};
}

struct Linear {
    double r, g, b;
    double y() const
    {
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }
    bool inGamut() const
    {
        const auto ok = [](double v) {
            return v >= -0.02 && v <= 100.02;
        };
        return ok(r) && ok(g) && ok(b);
    }
};

Linear camToLinear(double j, double chroma, double hue)
{
    const Viewing &vc = viewing();
    const double alpha = chroma == 0 || j == 0 ? 0 : chroma / std::sqrt(j / 100);
    const double t = std::pow(alpha / std::pow(1.64 - std::pow(0.29, vc.n), 0.73), 1 / 0.9);
    const double hRad = hue * Pi / 180;
    const double eHue = 0.25 * (std::cos(hRad + 2) + 3.8);
    const double ac = vc.aw * std::pow(j / 100, 1 / vc.c / vc.z);
    const double p1 = eHue * (50000.0 / 13) * vc.nc * vc.nbb;
    const double p2 = ac / vc.nbb;
    const double hSin = std::sin(hRad), hCos = std::cos(hRad);
    const double gamma = 23 * (p2 + 0.305) * t / (23 * p1 + 11 * t * hCos + 108 * t * hSin);
    const double a = gamma * hCos, b = gamma * hSin;
    const double adapted[3] = {
        (460 * p2 + 451 * a + 288 * b) / 1403,
        (460 * p2 - 891 * a - 261 * b) / 1403,
        (460 * p2 - 220 * a - 6300 * b) / 1403,
    };
    double f[3];
    for (int i = 0; i < 3; ++i) {
        const double base = std::max(0.0, 27.13 * std::abs(adapted[i]) / (400 - std::abs(adapted[i])));
        f[i] = std::copysign(100 / vc.fl * std::pow(base, 1 / 0.42), adapted[i]) / vc.rgbD[i];
    }
    const double x = 1.86206786 * f[0] - 1.01125463 * f[1] + 0.14918677 * f[2];
    const double y = 0.38752654 * f[0] + 0.62144744 * f[1] - 0.00897398 * f[2];
    const double z = -0.0158415 * f[0] - 0.03412294 * f[1] + 1.04996444 * f[2];
    return {3.2413774792388685 * x - 1.5376652402851851 * y - 0.49885366846268053 * z,
            -0.9691452513005321 * x + 1.8758853451067872 * y + 0.04156585616912061 * z,
            0.05562093689691305 * x - 0.20395524564742123 * y + 1.0571799111220335 * z};
}

/// The colour with this hue and exactly this tone, at this chroma or as close
/// to it as sRGB can reach, which is the definition of HCT.
Linear atChroma(double hue, double chroma, double targetY)
{
    double low = 0.0001, high = 100;
    for (int i = 0; i < 40; ++i) {
        const double mid = (low + high) / 2;
        (camToLinear(mid, chroma, hue).y() < targetY ? low : high) = mid;
    }
    return camToLinear((low + high) / 2, chroma, hue);
}

QColor hct(double hue, double chroma, double tone)
{
    if (tone <= 0) {
        return Qt::black;
    }
    if (tone >= 100) {
        return Qt::white;
    }
    const double targetY = yFromLstar(tone);
    if (chroma <= 0) {
        const int grey = delinearized(targetY); // CAM16's neutral axis isn't exactly sRGB grey.
        return QColor(grey, grey, grey);
    }
    Linear best = atChroma(hue, 0, targetY);
    const Linear full = atChroma(hue, chroma, targetY);
    if (full.inGamut()) {
        best = full;
    } else {
        double low = 0, high = chroma;
        for (int i = 0; i < 24; ++i) {
            const double mid = (low + high) / 2;
            const Linear candidate = atChroma(hue, mid, targetY);
            if (candidate.inGamut()) {
                best = candidate;
                low = mid;
            } else {
                high = mid;
            }
        }
    }
    return QColor(delinearized(best.r), delinearized(best.g), delinearized(best.b));
}

/// Material's variants rotate hue by an amount that depends on the seed's hue.
template<size_t N>
double rotatedHue(double hue, const double (&hues)[N], const double (&rotations)[N])
{
    for (size_t i = 0; i + 1 < N; ++i) {
        if (hues[i] <= hue && hue < hues[i + 1]) {
            return sanitizedHue(hue + rotations[i]);
        }
    }
    return hue;
}

constexpr double ExpressiveHues[9] = {0, 21, 51, 121, 151, 191, 271, 321, 360};
constexpr double ExpressiveSecondary[9] = {45, 95, 45, 20, 45, 90, 45, 45, 45};
constexpr double ExpressiveTertiary[9] = {120, 120, 20, 45, 20, 15, 20, 120, 120};

QVariant unwrapped(QVariant value)
{
    while (value.userType() == qMetaTypeId<QDBusVariant>()) {
        value = value.value<QDBusVariant>().variant();
    }
    return value;
}

std::optional<QVariant> readPortal(const char *key)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                       QStringLiteral("/org/freedesktop/portal/desktop"),
                                                       QStringLiteral("org.freedesktop.portal.Settings"),
                                                       QStringLiteral("ReadOne"));
    call << QString::fromLatin1(AppearanceGroup) << QString::fromLatin1(key);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, PortalTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return std::nullopt;
    }
    return unwrapped(reply.arguments().constFirst());
}

QString kdeglobalsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals");
}

QColor desktopAccent()
{
    const auto portal = readPortal("accent-color");
    if (portal && portal->userType() == qMetaTypeId<QDBusArgument>()) {
        double r = -1, g = -1, b = -1;
        const auto argument = portal->value<QDBusArgument>();
        argument.beginStructure();
        argument >> r >> g >> b;
        argument.endStructure();
        if (r >= 0 && r <= 1 && g >= 0 && g <= 1 && b >= 0 && b <= 1) {
            return QColor::fromRgbF(float(r), float(g), float(b));
        }
    }
    const QSettings globals(kdeglobalsPath(), QSettings::IniFormat);
    const QStringList rgb = globals.value(QStringLiteral("General/AccentColor")).toStringList();
    return rgb.size() == 3 ? QColor(rgb[0].toInt(), rgb[1].toInt(), rgb[2].toInt()) : FallbackAccent;
}

bool desktopIsDark()
{
    const auto portal = readPortal("color-scheme");
    const uint preference = portal ? portal->toUInt() : 0;
    if (preference != 0) {
        return preference == 1;
    }
    return QGuiApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
}
}

QJsonObject ColorScheme::generate(const QColor &seed, bool dark)
{
    const HueChroma source = camFrom(seed);
    const bool mono = source.chroma < MonochromeChroma;
    const double h = source.hue;

    struct Palette {
        double hue, chroma;
    };
    const Palette primary = mono ? Palette{h, 0} : Palette{h, 200}; // Vibrant.
    const Palette secondary = mono ? Palette{h, 0} : Palette{rotatedHue(h, ExpressiveHues, ExpressiveSecondary), 24};
    const Palette tertiary = mono ? Palette{h, 0} : Palette{rotatedHue(h, ExpressiveHues, ExpressiveTertiary), 32};
    const Palette neutral = mono ? Palette{h, 0} : Palette{h, 6}; // TonalSpot.
    const Palette variant = mono ? Palette{h, 0} : Palette{h, 8};
    const Palette error{25, 84};

    QJsonObject scheme;
    const auto set = [&](const char *role, const Palette &palette, double lightTone, double darkTone) {
        const QColor color = hct(palette.hue, palette.chroma, dark ? darkTone : lightTone);
        scheme.insert(QLatin1String(role), color.name(QColor::HexArgb));
    };
    const auto family = [&](const char *name, const char *onName, const char *container, const char *onContainer, const Palette &palette) {
        set(name, palette, 40, 80);
        set(onName, palette, 100, 20);
        set(container, palette, 90, 30);
        set(onContainer, palette, 30, 90);
    };

    if (mono) {
        // Material's monochrome variant: a near-white or near-black primary.
        set("primary", primary, 20, 90);
        set("onPrimary", primary, 100, 10);
        set("primaryContainer", primary, 85, 30);
        set("onPrimaryContainer", primary, 10, 90);
        set("inversePrimary", primary, 90, 20);
    } else {
        family("primary", "onPrimary", "primaryContainer", "onPrimaryContainer", primary);
        set("inversePrimary", primary, 80, 40);
    }
    family("secondary", "onSecondary", "secondaryContainer", "onSecondaryContainer", secondary);
    family("tertiary", "onTertiary", "tertiaryContainer", "onTertiaryContainer", tertiary);
    family("error", "onError", "errorContainer", "onErrorContainer", error);

    set("surface", neutral, 98, 6);
    set("onSurface", neutral, 10, 90);
    set("onSurfaceVariant", variant, 30, 80);
    set("surfaceContainerLowest", neutral, 100, 4);
    set("surfaceContainerLow", neutral, 96, 10);
    set("surfaceContainer", neutral, 94, 12);
    set("surfaceContainerHigh", neutral, 92, 17);
    set("surfaceContainerHighest", neutral, 90, 22);
    set("inverseSurface", neutral, 20, 90);
    set("onInverseSurface", neutral, 95, 20);
    set("outline", variant, 50, 60);
    set("outlineVariant", variant, 80, 30);
    return scheme;
}

ColorScheme::ColorScheme(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::sessionBus().connect(QStringLiteral("org.freedesktop.portal.Desktop"),
                                          QStringLiteral("/org/freedesktop/portal/desktop"),
                                          QStringLiteral("org.freedesktop.portal.Settings"),
                                          QStringLiteral("SettingChanged"),
                                          this,
                                          SLOT(onSettingChanged(QString, QString, QDBusVariant)));
    reload();
}

QString ColorScheme::json() const
{
    return m_json;
}

bool ColorScheme::reducedMotion() const
{
    const QSettings globals(kdeglobalsPath(), QSettings::IniFormat);
    return globals.value(QStringLiteral("KDE/AnimationDurationFactor"), 1.0).toDouble() <= 0;
}

void ColorScheme::onSettingChanged(const QString &group, const QString &, const QDBusVariant &)
{
    if (group == QLatin1String(AppearanceGroup)) {
        reload();
    }
}

void ColorScheme::reload()
{
    const QString json = QString::fromUtf8(QJsonDocument(generate(desktopAccent(), desktopIsDark())).toJson(QJsonDocument::Compact));
    if (json != m_json) {
        m_json = json;
        Q_EMIT jsonChanged();
    }
}
