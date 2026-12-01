#pragma once

#include "../ui/MenuEditorWindow.h"
#include <QComboBox>
#include <QSpinBox>
#include <QSize>
#include <QVariant>

// Parameterized window cases drive the actual width, height and mode controls.
class MenuPreviewWindowCases
{
public:
    explicit MenuPreviewWindowCases(MenuEditorWindow& editor, QList<QSize> sizes = {{1280,720},{640,480},{960,540}})
        : editor(editor), sizes(std::move(sizes)) {}
    int count() const { return sizes.size(); }
    int currentIndex() const { return index; }
    QVariant itemData(int value) const { return sizes.value(value); }
    QVariant currentData() const { return itemData(index); }
    int findData(const QVariant& value)
    {
        const QSize size = value.toSize();
        const int existing = sizes.indexOf(size);
        if (existing >= 0) return existing;
        sizes.append(size);
        return sizes.size() - 1;
    }
    void addItem(const QString&, const QVariant& size) { findData(size); }
    void setCurrentIndex(int value)
    {
        if (value < 0 || value >= sizes.size()) return;
        index = value;
        editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(sizes[index].width());
        editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(sizes[index].height());
    }
private:
    MenuEditorWindow& editor;
    QList<QSize> sizes;
    int index = 0;
};
