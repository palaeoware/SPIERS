/**
 * @file
 * Source: Unit tests of SPIERSview's Project and ProjectManager
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "project/project.h"
#include "project/projectmanager.h"

#include <QTest>
#include <QWeakPointer>

/**
 *
 * Project and ProjectManager without a window or an OpenGL context. As more of
 * SPIERSview's state moves into Project, its defaults and rules are tested here.
 *
 **/
class TestProjectUnit : public QObject
{
    Q_OBJECT

private slots:
    void freshProjectHasNoInformation();
    void informationIsKeptAsSet();
    void freshProjectIsNotFromAnyFileKind();
    void freshProjectHasNoScaleOrBox();
    void freshProjectCountsNoTriangles();
    void freshProjectHasNoPiecesOrObjects();
    void freshProjectHasTheStartingViewSettings();
    void freshProjectHasTheMenusStartingSwitches();
    void objectIdsAreNeverReused();
    void managerStartsWithNoProject();
    void firstManagerIsTheInstance();
    void freshProjectReplacesTheOld();
    void heldProjectOutlivesItsReplacement();
};

void TestProjectUnit::freshProjectHasNoInformation()
{
    const Project project;
    const ProjectInformation &information = project.information();
    QVERIFY(information.titles.isEmpty());
    QVERIFY(information.comments.isEmpty());
    QVERIFY(information.references.isEmpty());
    QVERIFY(information.authors.isEmpty());
    QVERIFY(information.specimens.isEmpty());
    QVERIFY(information.provenances.isEmpty());
    QVERIFY(information.classificationNames.isEmpty());
    QVERIFY(information.classificationRanks.isEmpty());
}

void TestProjectUnit::informationIsKeptAsSet()
{
    Project project;
    project.information().titles.append(QStringLiteral("Title"));
    project.information().classificationRanks.append(QStringLiteral("Order"));
    project.information().classificationNames.append(QStringLiteral("Cubida"));
    const Project &constant = project;
    QCOMPARE(constant.information().titles, QStringList{QStringLiteral("Title")});
    QCOMPARE(constant.information().classificationRanks, QStringList{QStringLiteral("Order")});
    QCOMPARE(constant.information().classificationNames, QStringList{QStringLiteral("Cubida")});
}

void TestProjectUnit::freshProjectIsNotFromAnyFileKind()
{
    const Project project;
    const ProjectFileState &state = project.fileState();
    QVERIFY(!state.isSP2);
    QVERIFY(!state.sp2Lock);
    QVERIFY(!state.containsPresurfaced);
    QVERIFY(!state.containsNonPresurfaced);
    QVERIFY(!state.isVaxmlMode);
    QVERIFY(state.stlHash.isEmpty());
    QVERIFY(state.fileName.isEmpty());
    QVERIFY(state.currentFile.isEmpty());
    QVERIFY(!state.isFileDirty);
    QVERIFY(!state.isFileLoaded);
}

void TestProjectUnit::freshProjectHasNoScaleOrBox()
{
    const Project project;
    const ProjectGeometry &geometry = project.geometry();
    QCOMPARE(geometry.globalRescale, 0.0f);
    QCOMPARE(geometry.mmPerUnit, 0.0f);
    QCOMPARE(geometry.minX, 0.0f);
    QCOMPARE(geometry.maxX, 0.0f);
    QCOMPARE(geometry.minY, 0.0f);
    QCOMPARE(geometry.maxY, 0.0f);
    QCOMPARE(geometry.minZ, 0.0f);
    QCOMPARE(geometry.maxZ, 0.0f);
    QVERIFY(!geometry.isFirstObject);
}

void TestProjectUnit::freshProjectCountsNoTriangles()
{
    const Project project;
    QCOMPARE(project.triangleCounts().totalTriangles, qint64(0));
    QCOMPARE(project.triangleCounts().modelKTr, 0);
}

void TestProjectUnit::freshProjectHasNoPiecesOrObjects()
{
    const Project project;
    QVERIFY(project.spvs().isEmpty());
    QVERIFY(project.objects().isEmpty());
}

void TestProjectUnit::objectIdsAreNeverReused()
{
    Project project;
    const int first = project.newObjectId();
    const int second = project.newObjectId();
    QVERIFY(first > 0);
    QVERIFY(second != first);
    QCOMPARE(project.newObjectId(), second + 1);
    Project other;
    QCOMPARE(other.newObjectId(), first); // each project counts from the start
}

void TestProjectUnit::freshProjectHasTheMenusStartingSwitches()
{
    // As the menus start in the form (mainwindow.ui)
    const Project project;
    const ProjectOptions &options = project.options();
    QVERIFY(!options.autoResurface);
    QVERIFY(!options.saveMemory);
    QVERIFY(!options.quadricFidelityReduction);
    QVERIFY(options.exportHiddenObjects);
    QVERIFY(!project.viewSettings().showScaleBall);
}

void TestProjectUnit::freshProjectHasTheStartingViewSettings()
{
    const Project project;
    const ProjectViewSettings &settings = project.viewSettings();
    QVERIFY(!settings.showScaleGrid);
    QVERIFY(!settings.showMinorGridValues);
    QVERIFY(settings.showMinorGridLines);
    QCOMPARE(settings.colorGridRed, 0); // MainWindow's constructor sets the colours
    QCOMPARE(settings.scaleBallScale, 0.0f);
    QCOMPARE(settings.scaleMatrix[0], 0.0f);
    QCOMPARE(settings.mainLightXYAngle, 120);
    QCOMPARE(settings.mainLightZPos, -20);
    QCOMPARE(settings.mainLightPower, 5);
    QCOMPARE(settings.mainLightColour, QColor(Qt::white));
    QCOMPARE(settings.mainLightShadows, ShadowMode::Soft);
    QVERIFY(settings.secondaryLightActive);
    QCOMPARE(settings.secondaryLightXYAngle, 260);
    QCOMPARE(settings.secondaryLightZPos, -10);
    QCOMPARE(settings.secondaryLightPower, 4);
    QCOMPARE(settings.secondaryLightShadows, ShadowMode::None);
    QVERIFY(!settings.headlightActive);
    QCOMPARE(settings.headlightPower, 3);
    QCOMPARE(settings.headlightShadows, ShadowMode::None);
}

void TestProjectUnit::managerStartsWithNoProject()
{
    ProjectManager manager;
    QVERIFY(manager.currentProject().isNull());
}

void TestProjectUnit::firstManagerIsTheInstance()
{
    QVERIFY(ProjectManager::instance() == nullptr);
    QVERIFY(ProjectManager::current().isNull());
    {
        ProjectManager first;
        ProjectManager second;
        QCOMPARE(ProjectManager::instance(), &first);
        first.replaceWithFreshProject();
        QCOMPARE(ProjectManager::current(), first.currentProject());
        QCOMPARE(requireProject(), first.currentProject());
    }
    QVERIFY(ProjectManager::instance() == nullptr);
}

void TestProjectUnit::freshProjectReplacesTheOld()
{
    ProjectManager manager;
    const ProjectPtr first = manager.replaceWithFreshProject();
    first->information().titles.append(QStringLiteral("Old"));
    const ProjectPtr second = manager.replaceWithFreshProject();
    QVERIFY(first != second);
    QCOMPARE(manager.currentProject(), second);
    QVERIFY(second->information().titles.isEmpty());
}

void TestProjectUnit::heldProjectOutlivesItsReplacement()
{
    ProjectManager manager;
    ProjectPtr held = manager.replaceWithFreshProject();
    const QWeakPointer<Project> watch = held;
    manager.replaceWithFreshProject();
    QVERIFY(!watch.isNull());
    held.reset();
    QVERIFY(watch.isNull());
}

QTEST_GUILESS_MAIN(TestProjectUnit)
#include "tst_projectunit.moc"
