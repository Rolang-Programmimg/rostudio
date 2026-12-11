#pragma once

#include "filepicker.h"

// Native file dialogs for platforms without an XDG D-Bus portal (macOS,
// Windows). Used there instead of PortalFilePicker.
class NativeFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit NativeFilePicker(QObject *parent = nullptr);

    void openFile() override;
    void saveFile(const QUrl &suggestedUrl) override;
    void openFolder() override;
};
