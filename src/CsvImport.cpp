#include "CsvImport.h"

#include <QHash>

namespace {

struct Row {
    int line;
    QStringList cells;
};

// RFC 4180: quoted cells may contain separators, quotes ("") and line breaks.
QList<Row> splitCsv(const QString &text, QChar sep)
{
    QList<Row> rows;
    Row row{1, {}};
    QString cell;
    bool quoted = false;    // inside quotes now
    bool wasQuoted = false; // this cell was quoted, so its spaces are intentional
    int line = 1;

    auto endCell = [&] {
        row.cells << (wasQuoted ? cell : cell.trimmed());
        cell.clear();
        wasQuoted = false;
    };
    auto endRow = [&] {
        endCell();
        if (!row.cells.join(QString()).isEmpty())
            rows << row;
        row = {line, {}};
    };

    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c == '\n')
            ++line;
        if (quoted) {
            if (c != '"') cell += c;
            else if (i + 1 < text.size() && text[i + 1] == '"') { cell += c; ++i; }
            else quoted = false;
        } else if (c == '"' && cell.trimmed().isEmpty()) {
            cell.clear();
            quoted = wasQuoted = true;
        } else if (c == sep) {
            endCell();
        } else if (c == '\n') {
            endRow();
        } else if (c != '\r' && !(wasQuoted && c.isSpace())) {
            cell += c;
        }
    }
    endRow();
    return rows;
}

QString normalized(QString header)
{
    header = header.toLower();
    header.remove(' ').remove('_').remove('-');
    static const QHash<QString, QString> aliases{
        {"server", "address"}, {"host", "address"}, {"domain", "address"},
        {"extension", "username"}, {"user", "username"}, {"password", "secret"},
        {"name", "displayname"}, {"authuser", "authusername"}, {"proxy", "outboundproxy"},
        {"expiry", "registerexpiry"}, {"stun", "stunserver"}};
    return aliases.value(header, header);
}

const QStringList kColumns{"displayname", "address", "port", "username", "secret", "transport",
                           "authusername", "outboundproxy", "registerexpiry", "stunserver",
                           "srtp", "dtmf", "autoanswer"};

const QString kHeader = QStringLiteral(
    "display_name,address,port,username,secret,transport,auth_username,outbound_proxy,"
    "register_expiry,stun_server,srtp,dtmf,auto_answer\r\n");

bool parseBool(const QString &text, bool &out)
{
    const QString t = text.toLower();
    if (t == "yes" || t == "true" || t == "1" || t == "on") out = true;
    else if (t == "no" || t == "false" || t == "0" || t == "off") out = false;
    else return false;
    return true;
}

} // namespace

CsvResult parsePhonesCsv(const QString &input)
{
    CsvResult result;
    QString text = input;
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);

    // Excel saves with ; in many locales. Decide from the header row.
    const QString firstLine = text.trimmed().section('\n', 0, 0);
    const QChar sep = firstLine.count(';') > firstLine.count(',') ? ';' : ',';

    const QList<Row> rows = splitCsv(text, sep);
    if (rows.isEmpty()) {
        result.errors << "The file is empty.";
        return result;
    }

    QHash<QString, int> column;
    for (int i = 0; i < rows[0].cells.size(); ++i) {
        const QString name = normalized(rows[0].cells[i]);
        if (name.isEmpty())
            continue;
        if (!kColumns.contains(name))
            result.errors << QString("Unknown column \"%1\" was ignored.").arg(rows[0].cells[i]);
        else
            column[name] = i;
    }
    if (!column.contains("address") || !column.contains("username")) {
        result.errors << "The first row must contain column names, including \"address\" and "
                         "\"username\". Download the template for an example.";
        return result;
    }

    for (const Row &row : rows.mid(1)) {
        auto value = [&](const char *name) {
            const int i = column.value(name, -1);
            return i >= 0 && i < row.cells.size() ? row.cells[i] : QString();
        };
        QStringList problems;
        PhoneConfig c = PhoneConfig::create();
        c.displayName = value("displayname");
        c.address = value("address");
        c.username = value("username");
        c.secret = value("secret");
        c.authUsername = value("authusername");
        c.outboundProxy = value("outboundproxy");
        c.stunServer = value("stunserver");

        if (row.cells.size() > rows[0].cells.size())
            problems << "more values than columns";
        if (c.displayName.size() > 100) problems << "display_name is longer than 100 characters";
        if (c.address.isEmpty()) problems << "address is missing";
        else if (!isValidHost(c.address)) problems << QString("invalid address \"%1\"").arg(c.address);
        if (c.username.isEmpty()) problems << "username is missing";
        else if (!isValidUsername(c.username)) problems << QString("invalid username \"%1\"").arg(c.username);
        if (!c.outboundProxy.isEmpty() && !isValidHostPort(c.outboundProxy))
            problems << QString("invalid outbound_proxy \"%1\"").arg(c.outboundProxy);
        if (!c.stunServer.isEmpty() && !isValidHostPort(c.stunServer))
            problems << QString("invalid stun_server \"%1\"").arg(c.stunServer);

        auto number = [&](const char *key, const char *label, int min, int max, int &out) {
            const QString v = value(key);
            if (v.isEmpty())
                return;
            bool ok = false;
            const int n = v.toInt(&ok);
            if (!ok || n < min || n > max)
                problems << QString("%1 must be a number from %2 to %3").arg(label).arg(min).arg(max);
            else
                out = n;
        };
        number("port", "port", 1, 65535, c.port);
        number("registerexpiry", "register_expiry", 30, 86400, c.registerExpiry);

        if (const QString v = value("transport"); !v.isEmpty() && !fromString(v, c.transport))
            problems << "transport must be udp, tcp or tls";
        if (const QString v = value("srtp"); !v.isEmpty() && !fromString(v, c.srtp))
            problems << "srtp must be off, optional or required";
        if (const QString v = value("dtmf"); !v.isEmpty() && !fromString(v, c.dtmf))
            problems << "dtmf must be rfc2833 or info";
        if (const QString v = value("autoanswer"); !v.isEmpty() && !parseBool(v, c.autoAnswer))
            problems << "auto_answer must be yes or no";

        if (problems.isEmpty())
            result.phones << c;
        else
            result.errors << QString("Line %1 skipped: %2.").arg(row.line).arg(problems.join(", "));
    }
    if (rows.size() == 1)
        result.errors << "The file has column names but no phones.";
    return result;
}

QString csvTemplate()
{
    return kHeader + QStringLiteral(
        "Reception,pbx.example.com,5060,1001,change-me,udp,,,300,,off,rfc2833,no\r\n"
        "Warehouse,pbx.example.com,5061,1002,change-me,tls,,,300,,required,rfc2833,yes\r\n"
        "Minimal example,192.168.1.10,,1003,change-me,,,,,,,,\r\n");
}

QString phonesToCsv(const QList<PhoneConfig> &phones, bool includeSecrets)
{
    auto quote = [](QString v) {
        const bool needed = v.contains(',') || v.contains(';') || v.contains('"') || v.contains('\n')
            || v.contains('\r') || v != v.trimmed();
        return needed ? '"' + v.replace('"', "\"\"") + '"' : v;
    };
    QString out = QChar(0xFEFF) + kHeader; // the mark makes Excel read it as UTF-8
    for (const PhoneConfig &c : phones) {
        QStringList cells{c.displayName, c.address, c.port ? QString::number(c.port) : QString(), c.username,
                          includeSecrets ? c.secret : QString(), toString(c.transport), c.authUsername,
                          c.outboundProxy, QString::number(c.registerExpiry), c.stunServer, toString(c.srtp),
                          toString(c.dtmf), c.autoAnswer ? QString("yes") : QString("no")};
        for (QString &cell : cells)
            cell = quote(cell);
        out += cells.join(',') + "\r\n";
    }
    return out;
}
