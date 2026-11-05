#pragma once
// "Director's Cut" tab: build the DC overlay from a PS1 disc image.

#include <QWidget>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class RunPanel;
class BackgroundFormatRow;
class FfmpegRow;

class DcAssetsTab : public QWidget {
    Q_OBJECT
public:
    // `target` is the window-wide target game folder edit and `backgrounds` the
    // window-wide background format row (both owned by MainWindow),
    // `ffmpeg` the window-wide ffmpeg location.
    explicit DcAssetsTab(QLineEdit* target, BackgroundFormatRow* backgrounds, FfmpegRow* ffmpeg,
                         QWidget* parent = nullptr);

private slots:
    void onBrowseImage();
    // Re-checks whether the image is the Dual Shock Ver. disc and enables the
    // group of options only that disc has content for.
    void onImageChanged();

private:
    QLineEdit* m_image = nullptr;
    QLineEdit* m_target = nullptr;  // shared, not owned
    BackgroundFormatRow* m_backgrounds = nullptr;  // shared, not owned
    QComboBox* m_base = nullptr;
    QCheckBox* m_convert = nullptr;
    QCheckBox* m_subs = nullptr;
    QCheckBox* m_verify = nullptr;
    // Dual Shock Ver. (SLUS_007.47) additions, enabled for that disc only.
    QGroupBox* m_dsGroup = nullptr;
    QLabel* m_dsStatus = nullptr;
    QCheckBox* m_dsMusic = nullptr;
    QComboBox* m_dsFormat = nullptr;
    QSpinBox* m_dsQuality = nullptr;
    QCheckBox* m_dsMovies = nullptr;
    QCheckBox* m_dsWarning = nullptr;
    FfmpegRow* m_ffmpeg = nullptr;  // shared, not owned
    RunPanel* m_run = nullptr;
};
