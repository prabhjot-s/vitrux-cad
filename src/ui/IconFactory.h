#pragma once

#include <QIcon>
#include <QString>

namespace vtx {

class IconFactory {
public:
    static QIcon icon(const QString& name, int size = 20);
};

} // namespace vtx
