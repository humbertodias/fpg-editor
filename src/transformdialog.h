#pragma once
#include "fpg.h"
#include "language.h"
#include <QtWidgets>

class TransformDialog : public QDialog {
  QComboBox operation;
  QSpinBox widthBox, heightBox, left, top, angle;
  QCheckBox lock;
  QLabel error;

public:
  TransformDialog(const Sprite &src, int count, QWidget *parent)
      : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(loc("Transform images"));
    auto form = new QFormLayout(this);
    operation.addItems({loc("Resize"), loc("Rotate"),
                        loc("Mirror horizontally"), loc("Mirror vertically"),
                        loc("Crop")});
    form->addRow(loc("Images") + " (" + QString::number(count) + ")",
                 &operation);
    for (auto spin : {&left, &top, &widthBox, &heightBox})
      spin->setRange(spin == &left || spin == &top ? 0 : 1, 8192);
    widthBox.setValue(src.width);
    heightBox.setValue(src.height);
    angle.setRange(-359, 359);
    angle.setValue(90);
    angle.setSuffix("°");
    form->addRow("X", &left);
    form->addRow("Y", &top);
    form->addRow(loc("Width"), &widthBox);
    form->addRow(loc("Height"), &heightBox);
    lock.setText(loc("Keep aspect ratio"));
    lock.setChecked(count == 1);
    form->addRow(&lock);
    form->addRow(loc("Clockwise"), &angle);
    auto note = new QLabel(loc("Points outside the crop become undefined."));
    note->setWordWrap(true);
    form->addRow(note);
    error.setWordWrap(true);
    form->addRow(&error);
    error.hide();
    auto buttons = new QDialogButtonBox;
    buttons->addButton(loc("Apply"), QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(&widthBox, &QSpinBox::valueChanged, this, [this, src](int v) {
      if (lock.isChecked() && operation.currentIndex() == Transform::Resize) {
        QSignalBlocker guard(heightBox);
        heightBox.setValue(qRound(double(v) * src.height / src.width));
      }
    });
    connect(&heightBox, &QSpinBox::valueChanged, this, [this, src](int v) {
      if (lock.isChecked() && operation.currentIndex() == Transform::Resize) {
        QSignalBlocker guard(widthBox);
        widthBox.setValue(qRound(double(v) * src.width / src.height));
      }
    });
    auto constrain = [this, src](bool enabled) {
      bool active = enabled && operation.currentIndex() == Transform::Resize;
      int longest = std::max(src.width, src.height);
      widthBox.setMaximum(active ? qRound(8192.0 * src.width / longest) : 8192);
      heightBox.setMaximum(active ? qRound(8192.0 * src.height / longest)
                                  : 8192);
      if (active) {
        QSignalBlocker guard(heightBox);
        heightBox.setValue(
            qRound(double(widthBox.value()) * src.height / src.width));
      }
    };
    connect(&lock, &QCheckBox::toggled, this, constrain);
    auto update = [this, form, note, count, constrain](int kind) {
      constrain(lock.isChecked());
      bool crop = kind == Transform::Crop, resize = kind == Transform::Resize;
      form->setRowVisible(&left, crop);
      form->setRowVisible(&top, crop);
      form->setRowVisible(&widthBox, resize || crop);
      form->setRowVisible(&heightBox, resize || crop);
      form->setRowVisible(&lock, resize && count == 1);
      form->setRowVisible(&angle, kind == Transform::Rotate);
      form->setRowVisible(note, crop);
      error.hide();
      adjustSize();
    };
    connect(&operation, &QComboBox::currentIndexChanged, this, update);
    update(0);
  }
  std::function<bool(Transform)> apply;
  void accept() override {
    if (apply({static_cast<Transform::Kind>(operation.currentIndex()),
               widthBox.value(), heightBox.value(), left.value(), top.value(),
               angle.value()}))
      QDialog::accept();
    else {
      error.setText(loc("Check the crop bounds and image size limits."));
      error.show();
      adjustSize();
    }
  }
};
