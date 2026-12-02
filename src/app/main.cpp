#include <QApplication>
#include <QCoreApplication>
#include <QLockFile>
#include <QMessageBox>
#include <QStringList>
#include <QString>

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "BarcodeDecoder.h"
#include "camera-harness.h"
#include "BarcodeAssetService.h"
#include "BillPdfService.h"
#include "CartService.h"
#include "CheckoutService.h"
#include "DiscountService.h"
#include "HistoryService.h"
#include "IdGenerator.h"
#include "ManagerPinService.h"
#include "PosScanner.h"
#include "PosStorage.h"
#include "PosWindow.h"
#include "PricingCalculator.h"
#include "ProductService.h"
#include "ReportService.h"

namespace {

struct StartupOptions {
    bool valid = true;
    std::optional<std::filesystem::path> importSource {};
    QString error {};
};

StartupOptions parseStartupOptions(const QStringList &arguments)
{
    StartupOptions options;
    const QStringList args = arguments.mid(1);
    if (args.isEmpty()) {
        return options;
    }

    if (args.size() == 2 && args.at(0) == QStringLiteral("--import-increment2-catalogue")) {
        if (args.at(1).trimmed().isEmpty()) {
            options.valid = false;
            options.error = QStringLiteral(
                "Missing source directory for --import-increment2-catalogue.\n\n"
                "Usage: Eyeris [--import-increment2-catalogue <source-root>]");
            return options;
        }
        options.importSource = std::filesystem::u8path(args.at(1).toUtf8().constData());
        return options;
    }

    options.valid = false;
    if (args.at(0) == QStringLiteral("--import-increment2-catalogue")) {
        options.error = QStringLiteral(
            "Expected exactly one <source-root> directory after --import-increment2-catalogue.\n\n"
            "Usage: Eyeris [--import-increment2-catalogue <source-root>]");
    } else {
        options.error = QStringLiteral(
            "Unsupported startup argument \"%1\".\n\n"
            "Usage: Eyeris [--import-increment2-catalogue <source-root>]")
                            .arg(args.at(0));
    }
    return options;
}

Status ensureDataDirectory(const std::filesystem::path &dataRoot)
{
    namespace fs = std::filesystem;
    std::error_code error;
    if (fs::exists(dataRoot, error)) {
        if (error) {
            return {false, "Could not inspect project data directory \"" + dataRoot.u8string() +
                               "\": " + error.message()};
        }
        if (!fs::is_directory(dataRoot, error) || error) {
            return {false, "Project data path is not a directory: \"" + dataRoot.u8string() + "\"."};
        }
        return {true, {}};
    }
    if (error) {
        return {false, "Could not inspect project data directory \"" + dataRoot.u8string() +
                           "\": " + error.message()};
    }
    if (!fs::create_directories(dataRoot, error) && error) {
        return {false, "Could not create project data directory \"" + dataRoot.u8string() +
                           "\": " + error.message()};
    }
    return {true, {}};
}

Status acquireStoreLock(QLockFile &storeLock, const std::filesystem::path &dataRoot,
                        const QString &lockPath)
{
    if (storeLock.tryLock(5000)) {
        return {true, {}};
    }

    const std::string rootStr = dataRoot.u8string();
    switch (storeLock.error()) {
    case QLockFile::LockFailedError:
        return {false, "Another Eyeris instance is already using \"" + rootStr +
                           "\". Close the existing instance before starting Eyeris."};
    case QLockFile::PermissionError:
        return {false, "Permission denied creating the store lock at \"" +
                           lockPath.toStdString() + "\"."};
    default:
        return {false, "Could not acquire the store lock for \"" + rootStr + "\"."};
    }
}

QString formatLoadError(const Status &loaded, const std::filesystem::path &dataRoot,
                        const std::optional<std::filesystem::path> &importSource)
{
    const QString rootPath = QString::fromStdString(dataRoot.u8string());
    QString message = loaded.message.empty()
                          ? QStringLiteral("Could not load POS data at \"%1\".").arg(rootPath)
                          : QString::fromStdString(loaded.message);

    const bool legacyOrMixed =
        loaded.message.find("Legacy Increment 2") != std::string::npos ||
        loaded.message.find("Incomplete or mixed") != std::string::npos;
    if (legacyOrMixed) {
        message += QStringLiteral(
            "\n\nExisting files at \"%1\" were not modified or moved.\n"
            "Move or copy legacy files to a separate backup directory so \"%1\" is empty, "
            "then relaunch Eyeris (optionally with --import-increment2-catalogue <backup-root>).")
                       .arg(rootPath);
        if (importSource.has_value()) {
            message += QStringLiteral(
                           "\n\nImport from \"%1\" requires an empty Increment 3 destination at \"%2\".")
                           .arg(QString::fromStdString(importSource->u8string()), rootPath);
        }
    }
    return message;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Eyeris"));
    QApplication::setOrganizationName(QStringLiteral("Eyeris"));

    const StartupOptions options = parseStartupOptions(QCoreApplication::arguments());
    if (!options.valid) {
        QMessageBox::critical(nullptr, QStringLiteral("Eyeris"), options.error);
        return 1;
    }

    const auto dataRoot = std::filesystem::u8path(EYERIS_PROJECT_DATA_DIR);
    const Status dirReady = ensureDataDirectory(dataRoot);
    if (!dirReady.success) {
        QMessageBox::critical(nullptr, QStringLiteral("Eyeris"),
                              QString::fromStdString(dirReady.message));
        return 1;
    }

    const QString lockPath = QString::fromStdString((dataRoot / ".eyeris.lock").u8string());
    QLockFile storeLock(lockPath);
    storeLock.setStaleLockTime(0);
    const Status locked = acquireStoreLock(storeLock, dataRoot, lockPath);
    if (!locked.success) {
        QMessageBox::critical(nullptr, QStringLiteral("Eyeris"),
                              QString::fromStdString(locked.message));
        return 1;
    }

    PosStorage store(dataRoot);
    const Status loaded = store.load();
    if (!loaded.success) {
        QMessageBox::critical(nullptr, QStringLiteral("Eyeris"),
                              formatLoadError(loaded, dataRoot, options.importSource));
        return 1;
    }

    if (options.importSource.has_value()) {
        const Status imported = store.importIncrement2Catalogue(*options.importSource);
        if (!imported.success) {
            QMessageBox::critical(
                nullptr, QStringLiteral("Eyeris"),
                QStringLiteral("Could not import Increment 2 catalogue from \"%1\" into \"%2\":\n\n%3\n\n"
                               "The source directory was not modified.")
                    .arg(QString::fromStdString(options.importSource->u8string()),
                         QString::fromStdString(dataRoot.u8string()),
                         QString::fromStdString(imported.message)));
            return 1;
        }
    }

    BarcodeAssetService images(dataRoot);
    const IdGenerator ids;
    ProductService products(store, images, ids);
    CartService cart(products);
    const PricingCalculator pricing;
    DiscountService discounts(store);
    ImageSource camera;
    const BarcodeDecoder decoder;
    PosScanner scanner(camera, decoder);
    const BillPdfService pdf(dataRoot);
    HistoryService history(store, products, pdf);
    const Status pdfRecovered = history.recoverPdfRemovals();
    CheckoutService checkout(store, products, pricing, discounts, ids, history);
    const ReportService reports(store, products);
    ManagerPinService access(&app);

    PosWindow window(products, discounts, cart, scanner, checkout, history, reports, access);
    if (!pdfRecovered.success) {
        window.setPdfRecoveryWarning(
            pdfRecovered.message.empty()
                ? std::string("Startup PDF recovery failed. Affected PDF and archive actions are unavailable until resolved.")
                : pdfRecovered.message);
    }
    window.show();
    return app.exec();
}
