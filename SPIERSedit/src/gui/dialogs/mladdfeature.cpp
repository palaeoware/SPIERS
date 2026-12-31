#include "gui/dialogs/mladdfeature.h"
#include "ui_mladdfeature.h"
#include "ml/features/mlfeature.h"

#include <QList>
#include "ml/features/mlfeaturecontrast.h"
#include "ml/features/mlfeaturedifferenceofgaussians.h"
#include "ml/features/mlfeatureintensity.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/features/mlfeaturegradient.h"
#include "ml/features/mlfeaturevariance.h"
#include "ml/features/mlfeaturelog.h"
#include "ml/features/mlfeaturehessian.h"
#include "ml/features/mlfeaturegradientcomponent.h"
#include "ml/features/mlfeaturetensorcomponentlocal.h"
#include "ml/features/mlfeaturetensorcomponentwide.h"
#include "ml/features/mlfeaturetensortracelocal.h"
#include "ml/features/mlfeaturetensortracewide.h"
#include "ml/features/mlfeaturetensordeterminantlocal.h"
#include "ml/features/mlfeaturetensordeterminantwide.h"
#include "ml/features/mlfeaturetensorcoherencelocal.h"
#include "ml/features/mlfeaturetensorcoherencewide.h"

MLAddFeature::MLAddFeature(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::MLAddFeature)
{
    ui->setupUi(this);

    populateCombos();
    connect(ui->cmbType,
            &QComboBox::currentIndexChanged,
            this,
            &MLAddFeature::refresh);

    refresh();
}

MLAddFeature::~MLAddFeature()
{
    delete ui;
}

void MLAddFeature::on_buttonBox_accepted()
{

    resultValid = true;
    hide();
}

MLFeature *MLAddFeature::createNewFeature()
{
    int dummyIndex = ui->cmbType->currentData().toInt();
    MLFeature *dummy = dummyFeatures[dummyIndex];

    MLFeature::Channel channel = (MLFeature::Channel)ui->cmbChannel->currentData().toInt();
    int arg1 = ui->cmbArg1->currentData().toInt();
    int arg2 = ui->cmbArg2->currentData().toInt();
    bool is3D = ui->chk3D->isChecked();
    MLFeature::FeatureType type = dummy->getType();

    return MLFeature::createFromData(
               type, channel, is3D, arg1, arg2);

}

void MLAddFeature::populateCombos()
{
    //Make dummy features, to get at their methods
    dummyFeatures.append(new MLFeatureIntensity(MLFeature::Channel::Intensity));
    dummyFeatures.append(new MLFeatureGaussian(MLFeature::Channel::Intensity, false, 1));
    dummyFeatures.append(new MLFeatureContrast(MLFeature::Channel::Intensity, false, 1));
    dummyFeatures.append(new MLFeatureDifferenceOfGaussians(MLFeature::Channel::Intensity, false, 2, 1));
    dummyFeatures.append(new MLFeatureGradient(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureVariance(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureLoG(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureHessian(MLFeature::Channel::Intensity, false, 2, MLFeatureHessian::HessianMode::Determinant));
    dummyFeatures.append(new MLFeatureGradientComponent(MLFeature::Channel::Intensity, 2, MLFeatureGradientComponent::GradientDirection::X));
    dummyFeatures.append(new MLFeatureTensorComponentLocal(MLFeature::Channel::Intensity, 2, MLFeatureTensorComponentLocal::TensorComponent::XX));
    dummyFeatures.append(new MLFeatureTensorComponentWide(MLFeature::Channel::Intensity, 2, MLFeatureTensorComponentWide::TensorComponent::XX));
    dummyFeatures.append(new MLFeatureTensorTraceLocal(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureTensorTraceWide(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureTensorDeterminantLocal(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureTensorDeterminantWide(MLFeature::Channel::Intensity, false, 2));
    dummyFeatures.append(new MLFeatureTensorCoherenceLocal(MLFeature::Channel::Intensity, 2));
    dummyFeatures.append(new MLFeatureTensorCoherenceWide(MLFeature::Channel::Intensity, 2));

    for (int i = 0; i < dummyFeatures.count(); i++)
    {
        ui->cmbType->addItem(dummyFeatures[i]->getPrettyName(), i);
    }

    for (int i = 0; i < 6; i++)
    {
        ui->cmbChannel->addItem(MLFeature::getPrettyChannel((MLFeature::Channel)i), i);
    }


}



void MLAddFeature::refresh() //changed type
{
    int dummyIndex = ui->cmbType->currentData().toInt();
    MLFeature *feature = dummyFeatures[dummyIndex];

    if (feature->getPretty3D() == "") //means no 2D/3D
        ui->chk3D->hide();
    else
        ui->chk3D->show();

    int arg1min = feature->getMinMaxForArgs(1, false);
    int arg2min = feature->getMinMaxForArgs(2, false);
    int arg1max = feature->getMinMaxForArgs(1, true);
    int arg2max = feature->getMinMaxForArgs(2, true);

    ui->cmbArg1->clear();
    for (int i = arg1min; i <= arg1max; i++)
    {
        ui->cmbArg1->addItem(feature->getArg1SetupString(i), i);
    }

    ui->cmbArg2->clear();
    for (int i = arg2min; i <= arg2max; i++)
    {
        ui->cmbArg2->addItem(feature->getArg2SetupString(i), i);
    }

    if (arg1max == arg1min)
        ui->cmbArg1->hide();
    else
        ui->cmbArg1->show();

    if (arg2max == arg2min)
        ui->cmbArg2->hide();
    else
        ui->cmbArg2->show();

}


void MLAddFeature::runDialog()
{
    resultValid = false;
    refresh();
    exec();
}

MLFeature *MLAddFeature::getResult()
{
    if (resultValid)
        return createNewFeature();
    else
        return nullptr;
}

