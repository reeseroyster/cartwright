// The offline half of an install: open what was downloaded, find the right
// patch and the right ROM, and make the game. Pure work with no state, so it
// runs on any thread and the tests call it directly.
#pragma once
#include <QString>
#include <QVector>

#include "romlibrary.h"

struct Candidate {
    QString name, format, note;
    patch::Bytes data;
    QString sourceCrc;
    bool matches = false;       // Made for a ROM the user has.
    bool mismatch = false;      // Made for a ROM the user does not have.
    bool recommended = false;
};

struct PatchJob {
    QByteArray download;
    QString downloadName;
    QVector<FoundRom> roms;     // Best first.
    QVector<FoundRom> others;   // Everything else, for patches that name their ROM.
    rom::Header header = rom::Header::Auto;
    QString pick;               // The patch the user chose, when there were several.
};

struct PatchOutcome {
    enum State { Done, Choose, Failed } state = Failed;
    QString error;
    QVector<Candidate> choices;
    patch::Bytes rom;
    QString patchName, format, romName, romCrc, neededCrc;
    rom::Platform platform = rom::Platform::Unknown;
    bool verified = false, headered = false, headerSure = true;
};

QVector<Candidate> findPatches(const QByteArray &download, const QString &name, QString *error);
PatchOutcome runPatch(const PatchJob &job);
