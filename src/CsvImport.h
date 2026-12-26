#pragma once
#include "PhoneConfig.h"

#include <QList>
#include <QStringList>

struct CsvResult {
    QList<PhoneConfig> phones;
    QStringList errors; // one line per problem, with the line number in the file
};

// First row must be a header. Columns may be in any order; separator is , or ;
CsvResult parsePhonesCsv(const QString &text);

QString csvTemplate();

// Same format, so the result can be imported again. Without secrets the column is left empty.
QString phonesToCsv(const QList<PhoneConfig> &phones, bool includeSecrets);
