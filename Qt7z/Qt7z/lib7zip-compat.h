#pragma once

// lib7zip uses the legacy 7-Zip names and expects public members afterwards.
#define MY_UNKNOWN_IMP1(i1) Z7_COM_UNKNOWN_IMP_1(i1) public:
#define MY_UNKNOWN_IMP2(i1, i2) Z7_COM_UNKNOWN_IMP_2(i1, i2) public:
#define MY_UNKNOWN_IMP3(i1, i2, i3) Z7_COM_UNKNOWN_IMP_3(i1, i2, i3) public:
#define INTERFACE_IArchiveOpenCallback(x) Z7_IFACEM_IArchiveOpenCallback(Z7_COM7F_IMP)
#define INTERFACE_IArchiveOpenVolumeCallback(x) Z7_IFACEM_IArchiveOpenVolumeCallback(Z7_COM7F_IMP)
