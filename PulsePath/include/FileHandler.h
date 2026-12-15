#ifndef FILEHANDLER_H
#define FILEHANDLER_H

#include <string>
#include "System.h"

// Each load function reads one file into the system. It returns true on success.
// On failure it returns false and message says what is wrong, with the line number.
// Load into a NEW System and throw it away if anything fails.
// Load order: city map, then ambulances and hospitals, then cases.
bool loadCityMap(System& sys, const std::string& path, std::string& message);
bool loadAmbulances(System& sys, const std::string& path, std::string& message);
bool loadHospitals(System& sys, const std::string& path, std::string& message);
bool loadCases(System& sys, const std::string& path, std::string& message);

// Each save function writes the current state to one file.
bool saveCityMap(const System& sys, const std::string& path, std::string& message);
bool saveAmbulances(const System& sys, const std::string& path, std::string& message);
bool saveHospitals(const System& sys, const std::string& path, std::string& message);
bool saveCases(const System& sys, const std::string& path, std::string& message);

// Loads city_map.txt, ambulances.txt, hospitals.txt and cases.txt from a folder
// into a brand new System. Returns nullptr if anything is wrong (message says what).
// The caller owns the returned System and must delete it.
System* loadSystem(const std::string& folder, std::string& message);

// Saves all four files into a folder. The folder must already exist.
bool saveSystem(const System& sys, const std::string& folder, std::string& message);

#endif