#include "EnglishTranslation.hpp"

#include <QFile>
#include <QJsonDocument>

namespace sn {
EnglishTranslation::EnglishTranslation()
{
    QFile dictionary(QStringLiteral(":/resources/english.json"));
    if (dictionary.open(QIODevice::ReadOnly))
        entries_ = QJsonDocument::fromJson(dictionary.readAll()).object();
}

bool EnglishTranslation::isEmpty() const
{
    return entries_.isEmpty();
}

QString EnglishTranslation::translate(const char*, const char* source, const char*, int) const
{
    return entries_.value(QString::fromUtf8(source)).toString();
}
}
