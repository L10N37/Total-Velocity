#pragma once
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace Support {
inline QString recipient() { return QStringLiteral("foxea88@gmail.com"); }
inline QUrl donationUrl()
{
    QUrl url("https://www.paypal.com/donate");
    QUrlQuery query;
    query.addQueryItem("business", recipient());
    query.addQueryItem("currency_code", "AUD");
    url.setQuery(query);
    return url;
}

inline void show(QWidget *parent, bool donate)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("Total Velocity");
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget;
    layout->addWidget(tabs);
    auto page = [tabs](const QString &name, const QString &title, const QString &body) {
        auto *panel = new QWidget;
        auto *box = new QVBoxLayout(panel);
        box->setContentsMargins(24,18,24,20);
        box->setSpacing(14);
        auto *heading = new QLabel(title);
        QFont font = heading->font();
        font.setBold(true);
        font.setPointSize(16);
        heading->setFont(font);
        box->addWidget(heading);
        auto *copy = new QLabel(body);
        copy->setWordWrap(true);
        copy->setTextInteractionFlags(Qt::TextSelectableByMouse);
        box->addWidget(copy);
        box->addStretch();
        tabs->addTab(panel, name);
        return box;
    };
    auto *info = page("About", "Total Velocity  " APP_VERSION,
        "Developed by VajskiDs Consoles\n\nXbox 360 FATX storage manager based on Velocity by Stevie Hetelekides and Adam Spindler.\n\nFree and open source under the GNU GPL.");
    auto *source = new QPushButton("View project on GitHub");
    info->addWidget(source);
    QObject::connect(source, &QPushButton::clicked, [] {
        QDesktopServices::openUrl(QUrl("https://github.com/L10N37/Total-Velocity"));
    });
    auto *giving = page("Donate", "Support VajskiDs Consoles",
        "Help fund Total Velocity development and hardware testing. All features are free.\n\nPayPal recipient: " + recipient()
        + "\nChoose the amount in AUD and confirm the recipient on PayPal.");
    auto *copy = new QPushButton("Copy email address");
    auto *open = new QPushButton("Open PayPal in browser");
    giving->addWidget(copy);
    giving->addWidget(open);
    QObject::connect(copy, &QPushButton::clicked, [copy] {
        QApplication::clipboard()->setText(recipient());
        copy->setText("Email copied");
    });
    QObject::connect(open, &QPushButton::clicked, [&dialog] {
        if (!QDesktopServices::openUrl(donationUrl()))
            QMessageBox::warning(&dialog, "Browser unavailable", "Copy the address to use PayPal manually.");
    });
    tabs->setCurrentIndex(donate ? 1 : 0);
    dialog.resize(470,335);
    dialog.exec();
}
}
