#pragma once

#include <QJsonObject>
#include <QTranslator>

namespace sn {
class EnglishTranslation final : public QTranslator {
public:
    EnglishTranslation();
    bool isEmpty() const override;
    QString translate(const char* context, const char* source, const char* comment, int count) const override;

private:
    QJsonObject entries_;
};
}
