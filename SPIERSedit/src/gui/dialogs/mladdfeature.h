#ifndef MLADDFEATURE_H
#define MLADDFEATURE_H

#include <QDialog>

namespace Ui {
class MLAddFeature;
}

class MLFeature;

class MLAddFeature : public QDialog
{
    Q_OBJECT

public:
    explicit MLAddFeature(QWidget *parent = nullptr);
    ~MLAddFeature();

    void runDialog();
    MLFeature *getResult();
private slots:
    void on_buttonBox_accepted();

    void refresh();
private:
    Ui::MLAddFeature *ui;
    bool resultValid;
    void populateCombos();
    QList<MLFeature *> dummyFeatures;
    MLFeature *createNewFeature();
};

#endif // MLADDFEATURE_H
