#pragma once
#include "base_dialog.h"

class AboutDialog : public BaseDialog
{
    Q_OBJECT
public:
    explicit AboutDialog(QWidget *parent = nullptr);

private:
    void initUi();
};
