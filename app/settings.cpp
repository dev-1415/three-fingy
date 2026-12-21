/*
    win11swipe settings — standalone Qt settings window.

    A single native window with every knob (sliders/spins/combos), prefilled
    from ~/.config/win11swipe/config.ini, saving line-preserving (comments
    survive) back to the same file. The plugin live-reloads gesture values
    and the registered "Visuals" QML singleton pushes card opacity/style
    into the switcher on the next swipe — no restarts anywhere.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QFile>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QVector>

static QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/win11swipe/config.ini");
}

static QString readKey(const QString &key, const QString &fallback)
{
    QSettings s(configPath(), QSettings::IniFormat);
    const QVariant v = s.value(QStringLiteral("Gesture/") + key, QVariant());
    return v.isValid() ? v.toString() : fallback;
}

// Line-preserving write: replace existing "key=" lines, append missing ones.
static void writeKey(const QString &key, const QString &value)
{
    QFile f(configPath());
    if (!f.open(QIODevice::ReadWrite | QIODevice::Text)) {
        return;
    }
    QTextStream in(&f);
    const QString all = in.readAll();
    f.reset();
    f.seek(0);
    f.resize(0);
    QTextStream out(&f);
    bool replaced = false;
    const QStringList lines = all.split(QLatin1Char('\n'));
    for (const QString &t : lines) {
        const int eq = t.indexOf(QLatin1Char('='));
        const bool isKeyLine = eq > 0 && t.left(eq).trimmed() == key;
        if (!replaced && isKeyLine) {
            out << key << '=' << value << '\n';
            replaced = true;
        } else {
            out << t << '\n';
        }
    }
    if (!replaced) {
        out << key << '=' << value << '\n';
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win11swipe-settings"));

    QWidget win;
    win.setWindowTitle(QStringLiteral("Three fingy gesture Windows 10/11"));

    auto *form = new QFormLayout;

    auto *sens = new QDoubleSpinBox;
    sens->setRange(0.1, 8.0);
    sens->setSingleStep(0.1);
    sens->setDecimals(2);
    sens->setValue(readKey(QStringLiteral("sensitivity"), "1.0").toDouble());

    auto *sx = new QSpinBox;
    sx->setRange(10, 500);
    sx->setValue(readKey(QStringLiteral("step_x"), "90").toInt());

    auto *sy = new QSpinBox;
    sy->setRange(10, 500);
    sy->setValue(readKey(QStringLiteral("step_y"), "90").toInt());

    auto *dz = new QSpinBox;
    dz->setRange(5, 200);
    dz->setValue(readKey(QStringLiteral("deadzone"), "30").toInt());

    auto *wdm = new QSpinBox;
    wdm->setRange(10, 300);
    wdm->setValue(readKey(QStringLiteral("wrong_direction_max"), "70").toInt());

    // Card finish. The combo text is descriptive; the stored value is the
    // short style name the plugin/switcher understand.
    auto *style = new QComboBox;
    style->addItem(QStringLiteral("blur — frosted texture"), QStringLiteral("blur"));
    style->addItem(QStringLiteral("transparent — clean see-through"), QStringLiteral("transparent"));
    {
        QString cs = readKey(QStringLiteral("card_style"), QString());
        if (cs.isEmpty()) {
            cs = readKey(QStringLiteral("transparent_card"), "true") == QLatin1String("true")
                ? QStringLiteral("transparent") : QStringLiteral("blur");
        }
        const int idx = style->findData(cs);
        if (idx >= 0) {
            style->setCurrentIndex(idx);
        }
    }

    // Card opacity. Independent of the style: the style adds/removes the
    // frost texture, this knob controls how see-through the card is.
    auto *strength = new QSpinBox;
    strength->setRange(10, 100);
    {
        const double a = readKey(QStringLiteral("card_alpha"), QString()).toDouble();
        if (a >= 0.1 && a <= 1.0) {
            strength->setValue(qRound(a * 100));
        } else {
            const QString cs = readKey(QStringLiteral("card_style"), QString());
            const QString legacy = cs.isEmpty()
                ? (readKey(QStringLiteral("transparent_card"), "true") == QLatin1String("true")
                    ? QStringLiteral("transparent") : QStringLiteral("blur"))
                : cs;
            strength->setValue(legacy == QLatin1String("blur") ? 85 : 60);
        }
    }

    form->addRow(QStringLiteral("Drag sensitivity (0.1-8):"), sens);
    form->addRow(QStringLiteral("Horizontal step (px):"), sx);
    form->addRow(QStringLiteral("Vertical step (px):"), sy);
    form->addRow(QStringLiteral("Deadzone (px):"), dz);
    form->addRow(QStringLiteral("Wrong-direction max (px):"), wdm);
    form->addRow(QStringLiteral("Card opacity (%):"), strength);
    form->addRow(QStringLiteral("Card style:"), style);

    auto *hint = new QLabel(QStringLiteral(
        "Everything applies immediately — gesture values live, card\n"
        "opacity/style on your next swipe. No restarts needed."));
    hint->setWordWrap(true);

    auto *save = new QPushButton(QStringLiteral("Save"));
    QObject::connect(save, &QPushButton::clicked, [&]() {
        writeKey(QStringLiteral("sensitivity"), QString::number(sens->value()));
        writeKey(QStringLiteral("step_x"), QString::number(sx->value()));
        writeKey(QStringLiteral("step_y"), QString::number(sy->value()));
        writeKey(QStringLiteral("deadzone"), QString::number(dz->value()));
        writeKey(QStringLiteral("wrong_direction_max"), QString::number(wdm->value()));
        writeKey(QStringLiteral("card_alpha"), QString::number(strength->value() / 100.0));
        writeKey(QStringLiteral("card_style"), style->currentData().toString());
        win.close();
    });
    auto *cancel = new QPushButton(QStringLiteral("Cancel"));
    QObject::connect(cancel, &QPushButton::clicked, &win, &QWidget::close);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(save);

    auto *root = new QVBoxLayout;
    root->addWidget(new QLabel(QStringLiteral("<b>Three fingy gesture Windows 10/11</b>")));
    root->addLayout(form);
    root->addWidget(hint);
    root->addLayout(buttons);
    win.setLayout(root);

    win.resize(440, 0);
    win.show();
    return app.exec();
}
