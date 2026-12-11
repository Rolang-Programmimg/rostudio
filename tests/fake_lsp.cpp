// A tiny LSP server for the RoStudio tests. It speaks just enough of the
// protocol to exercise framing, diagnostics, hover, and shutdown without
// requiring a real rolang binary.

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>
#include <string>

namespace {

int contentLength = 0;

QJsonObject readMessage() {
    std::string line;
    contentLength = 0;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            break;
        if (line.rfind("Content-Length:", 0) == 0)
            contentLength = std::stoi(line.substr(15));
    }
    if (contentLength <= 0)
        return {};
    std::string body(contentLength, '\0');
    std::cin.read(body.data(), contentLength);
    return QJsonDocument::fromJson(QByteArray::fromStdString(body)).object();
}

void send(const QJsonObject &message) {
    const QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::cout << "Content-Length: " << body.size() << "\r\n\r\n";
    std::cout.write(body.constData(), body.size());
    std::cout.flush();
}

void publish(const QString &uri, const QString &message) {
    QJsonObject diagnostic{
        {QStringLiteral("range"),
         QJsonObject{{QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                     {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 3}}}}},
        {QStringLiteral("severity"), 1},
        {QStringLiteral("code"), 4},
        {QStringLiteral("source"), QStringLiteral("fake-rolang")},
        {QStringLiteral("message"), message},
    };
    send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                     {QStringLiteral("method"), QStringLiteral("textDocument/publishDiagnostics")},
                     {QStringLiteral("params"),
                      QJsonObject{{QStringLiteral("uri"), uri},
                                  {QStringLiteral("diagnostics"), QJsonArray{diagnostic}}}}});
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    for (;;) {
        const QJsonObject message = readMessage();
        if (message.isEmpty())
            return 0;
        const QString method = message.value(QStringLiteral("method")).toString();
        const QJsonValue id = message.value(QStringLiteral("id"));

        if (method == QLatin1String("initialize")) {
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonObject{{QStringLiteral("capabilities"),
                                           QJsonObject{{QStringLiteral("textDocumentSync"), 2},
                                                       {QStringLiteral("hoverProvider"), true}}},
                                          {QStringLiteral("serverInfo"),
                                           QJsonObject{{QStringLiteral("name"), QStringLiteral("fake-rolang")},
                                                       {QStringLiteral("version"), QStringLiteral("1")}}}}}});
        } else if (method == QLatin1String("textDocument/didOpen")) {
            const QJsonObject document = message.value(QStringLiteral("params"))
                                             .toObject()
                                             .value(QStringLiteral("textDocument"))
                                             .toObject();
            publish(document.value(QStringLiteral("uri")).toString(),
                    QStringLiteral("fake: this document has a problem"));
        } else if (method == QLatin1String("textDocument/didChange")) {
            const QJsonObject params = message.value(QStringLiteral("params")).toObject();
            const QString uri = params.value(QStringLiteral("textDocument"))
                                    .toObject()
                                    .value(QStringLiteral("uri"))
                                    .toString();
            const QString text = params.value(QStringLiteral("contentChanges"))
                                     .toArray()
                                     .first()
                                     .toObject()
                                     .value(QStringLiteral("text"))
                                     .toString();
            publish(uri, text.contains(QLatin1String("still bad"))
                            ? QStringLiteral("fake: still a problem")
                            : QStringLiteral("fake: fixed"));
        } else if (method == QLatin1String("textDocument/hover")) {
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonObject{{QStringLiteral("contents"),
                                           QJsonObject{{QStringLiteral("kind"), QStringLiteral("markdown")},
                                                       {QStringLiteral("value"),
                                                        QStringLiteral("```rolang\nbuild-> greet(name: string) -> string {\n```")}}},
                                          {QStringLiteral("range"),
                                           QJsonObject{{QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                                                       {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 3}}}}}}}});
        } else if (method == QLatin1String("textDocument/definition")) {
            const QString uri = message.value(QStringLiteral("params")).toObject()
                                    .value(QStringLiteral("textDocument")).toObject()
                                    .value(QStringLiteral("uri")).toString();
            const QJsonObject range{
                {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 3}}}};
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonObject{{QStringLiteral("uri"), uri},
                                          {QStringLiteral("range"), range}}}});
        } else if (method == QLatin1String("textDocument/references")) {
            const QString uri = message.value(QStringLiteral("params")).toObject()
                                    .value(QStringLiteral("textDocument")).toObject()
                                    .value(QStringLiteral("uri")).toString();
            auto location = [&uri](int line, int character) {
                const QJsonObject range{
                    {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character}}},
                    {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character + 3}}}};
                return QJsonObject{{QStringLiteral("uri"), uri},
                                   {QStringLiteral("range"), range}};
            };
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonArray{location(0, 0), location(1, 2)}}});
        } else if (method == QLatin1String("textDocument/documentSymbol")) {
            const QJsonObject range{
                {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 2}, {QStringLiteral("character"), 2}}}};
            const QJsonObject selection{
                {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 8}}},
                {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 13}}}};
            const QJsonObject symbol{
                {QStringLiteral("name"), QStringLiteral("greet")},
                {QStringLiteral("kind"), 12},
                {QStringLiteral("detail"), QStringLiteral("build-> greet")},
                {QStringLiteral("range"), range},
                {QStringLiteral("selectionRange"), selection}};
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"), QJsonArray{symbol}}});
        } else if (method == QLatin1String("textDocument/completion")) {
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("prt_")},
                                                     {QStringLiteral("kind"), 3},
                                                     {QStringLiteral("detail"), QStringLiteral("quickprt")}},
                                         QJsonObject{{QStringLiteral("label"), QStringLiteral("let")},
                                                     {QStringLiteral("kind"), 14},
                                                     {QStringLiteral("detail"), QStringLiteral("keyword")}}}}});
        } else if (method == QLatin1String("textDocument/signatureHelp")) {
            const QJsonObject parameter{
                {QStringLiteral("label"), QJsonArray{14, 18}}};
            const QJsonObject signature{
                {QStringLiteral("label"), QStringLiteral("build-> greet(name: str) -> string")},
                {QStringLiteral("parameters"), QJsonArray{parameter}}};
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonObject{{QStringLiteral("signatures"), QJsonArray{signature}},
                                          {QStringLiteral("activeSignature"), 0},
                                          {QStringLiteral("activeParameter"), 0}}}});
        } else if (method == QLatin1String("workspace/symbol")) {
            const QJsonObject location{
                {QStringLiteral("uri"), QStringLiteral("file:///tmp/fake.ro")},
                {QStringLiteral("range"),
                 QJsonObject{{QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 8}}},
                             {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 13}}}}}};
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("greet")},
                                                     {QStringLiteral("kind"), 12},
                                                     {QStringLiteral("location"), location}}}}});
        } else if (method == QLatin1String("textDocument/codeAction")) {
            const QString uri = message.value(QStringLiteral("params")).toObject()
                                    .value(QStringLiteral("textDocument")).toObject()
                                    .value(QStringLiteral("uri")).toString();
            const QJsonObject range{
                {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 1}, {QStringLiteral("character"), 0}}}};
            const QJsonObject edit{
                {QStringLiteral("range"), range},
                {QStringLiteral("newText"), QStringLiteral("")}};
            const QJsonObject changes{{uri, QJsonArray{edit}}};
            const QJsonObject action{
                {QStringLiteral("title"), QStringLiteral("Delete unused variable")},
                {QStringLiteral("kind"), QStringLiteral("quickfix")},
                {QStringLiteral("edit"), QJsonObject{{QStringLiteral("changes"), changes}}}};
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"), QJsonArray{action}}});
        } else if (method == QLatin1String("textDocument/rename")) {
            const QString uri = message.value(QStringLiteral("params")).toObject()
                                    .value(QStringLiteral("textDocument")).toObject()
                                    .value(QStringLiteral("uri")).toString();
            const QString newName = message.value(QStringLiteral("params")).toObject()
                                      .value(QStringLiteral("newName")).toString();
            const QJsonObject range{
                {QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 0}}},
                {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), 0}, {QStringLiteral("character"), 3}}}};
            const QJsonObject edit{
                {QStringLiteral("range"), range},
                {QStringLiteral("newText"), newName}};
            QJsonObject changes{{uri, QJsonArray{edit}}};
            if (newName == QLatin1String("multi_good")) {
                QString sibling = uri;
                sibling.replace(QStringLiteral("lsp.ro"), QStringLiteral("lsp2.ro"));
                changes.insert(sibling, QJsonArray{edit});
            }
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"),
                              QJsonObject{{QStringLiteral("changes"), changes}}}});
        } else if (method == QLatin1String("shutdown")) {
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"), QJsonValue::Null}});
        } else if (method == QLatin1String("exit")) {
            return 0;
        } else if (!id.isUndefined()) {
            send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                             {QStringLiteral("id"), id},
                             {QStringLiteral("result"), QJsonValue::Null}});
        }
    }
    return 0;
}
