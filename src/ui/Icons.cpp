#include "Icons.h"

#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

static const char *shape(Icon which)
{
    switch (which) {
    case Icon::Gear:
        return "<circle cx='12' cy='12' r='3.2'/><circle cx='12' cy='12' r='6.6'/>"
               "<path d='M12 2v3.2M12 18.8V22M2 12h3.2M18.8 12H22M4.9 4.9l2.3 2.3M16.8 16.8l2.3 2.3M4.9 19.1l2.3-2.3M16.8 7.2l2.3-2.3'/>";
    case Icon::Plus: return "<path d='M12 5v14M5 12h14'/>";
    case Icon::ThreePlus:
        return "<path d='M12 2.5v8M8 6.5h8M6 13.5v8M2 17.5h8M18 13.5v8M14 17.5h8'/>";
    case Icon::SinglePhone:
        return "<rect x='6.5' y='2.5' width='11' height='19' rx='2'/><path d='M11 18h2'/>";
    case Icon::ManyPhones:
        return "<rect x='3' y='3' width='7.5' height='7.5' rx='1.2'/><rect x='13.5' y='3' width='7.5' height='7.5' rx='1.2'/>"
               "<rect x='3' y='13.5' width='7.5' height='7.5' rx='1.2'/><rect x='13.5' y='13.5' width='7.5' height='7.5' rx='1.2'/>";
    case Icon::Mic:
        return "<rect x='9' y='2.5' width='6' height='11.5' rx='3'/><path d='M5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3.5'/>";
    case Icon::MicOff:
        return "<rect x='9' y='2.5' width='6' height='11.5' rx='3'/><path d='M5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3.5M3 3l18 18'/>";
    case Icon::Speaker:
        return "<path d='M4 9v6h4l5 4.5v-15L8 9zM16.5 8.5a5 5 0 0 1 0 7M19 5.5a9 9 0 0 1 0 13'/>";
    case Icon::SpeakerOff: return "<path d='M4 9v6h4l5 4.5v-15L8 9zM16.5 9.5l5 5M21.5 9.5l-5 5'/>";
    case Icon::Call:
        return "<path fill='COLOR' d='M6.6 3.5 9.4 4l1.2 4-2 1.6a13 13 0 0 0 5.8 5.8l1.6-2 4 1.2.5 2.8c0 1.700-1.200 3.100-2.900 3.100C10 20.500 3.500 14 3.500 6.400c0-1.700 1.400-2.900 3.100-2.900z'/>";
    case Icon::HangUp:
        return "<path fill='COLOR' d='M2.500 14.500c0-3.500 4.500-6 9.500-6s9.500 2.500 9.500 6v2l-5 1-1.200-3.300a13 13 0 0 0-6.600 0L7.500 17.500l-5-1z'/>";
    case Icon::Close: return "<path d='M6 6l12 12M18 6 6 18'/>";
    case Icon::More:
        return "<g fill='COLOR' stroke='none'><circle cx='5' cy='12' r='2'/><circle cx='12' cy='12' r='2'/><circle cx='19' cy='12' r='2'/></g>";
    }
    return "";
}

static QPixmap render(const QByteArray &svg, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    QSvgRenderer(svg).render(&p);
    return pm;
}

QIcon icon(Icon which, const QColor &color)
{
    QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='COLOR' "
                     "stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>";
    svg += shape(which);
    svg += "</svg>";
    svg.replace("COLOR", color.name().toLatin1());
    QIcon result;
    for (int size : {20, 40, 60}) // 1x, 2x, 3x screens
        result.addPixmap(render(svg, size));
    return result;
}

QIcon appIcon()
{
    const QByteArray svg =
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'><rect width='64' height='64' rx='14' fill='#1f2937'/>"
        "<g fill='#e5e7eb'><circle cx='20' cy='22' r='4.500'/><circle cx='32' cy='22' r='4.500'/>"
        "<circle cx='20' cy='34' r='4.500'/><circle cx='32' cy='34' r='4.500'/><circle cx='44' cy='34' r='4.500'/>"
        "<circle cx='20' cy='46' r='4.500'/><circle cx='32' cy='46' r='4.500'/><circle cx='44' cy='46' r='4.500'/></g>"
        "<circle cx='44' cy='22' r='7' fill='#22c55e'/></svg>";
    QIcon result;
    for (int size : {16, 32, 48, 64, 128, 256})
        result.addPixmap(render(svg, size));
    return result;
}
