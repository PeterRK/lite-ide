// From the repository root, build with Qt 6 and run:
// c++ -std=c++17 tools/icons/render.cpp -o /tmp/render-icons $(pkg-config --cflags --libs Qt6Svg Qt6Xml)
// /tmp/render-icons
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QDebug>

int main()
{
    QFile source("tools/icons/workbench.svg");
    QDomDocument sheet;
    if (!source.open(QIODevice::ReadOnly) || !sheet.setContent(&source)) {
        qWarning() << "Cannot read" << source.fileName();
        return 1;
    }

    const auto defs = sheet.documentElement().firstChildElement("defs");
    for (auto glyph = defs.firstChildElement("g"); !glyph.isNull(); glyph = glyph.nextSiblingElement("g")) {
        QDomDocument document;
        auto svg = document.importNode(sheet.documentElement(), false).toElement();
        document.appendChild(svg);
        auto group = document.createElement("g");
        const auto attributes = defs.attributes();
        for (int i = 0; i < attributes.count(); ++i) {
            const auto attr = attributes.item(i).toAttr();
            group.setAttribute(attr.name(), attr.value());
        }
        group.appendChild(document.importNode(glyph, true));
        svg.appendChild(group);
        QSvgRenderer renderer(document.toByteArray());
        if (!renderer.isValid()) return 1;
        QImage image(48, 48, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        for (const auto &target : glyph.attribute("data-targets").split(' ', Qt::SkipEmptyParts)) {
            QString component = target.section('/', 0, 0);
            if (component != "liteapp") component.prepend("plugins/");
            const QString filename = "liteidex/src/" + component + "/images/" + target.section('/', 1) + ".png";
            if (!image.save(filename)) {
                qWarning() << "Cannot write" << filename;
                return 1;
            }
        }
    }
}
