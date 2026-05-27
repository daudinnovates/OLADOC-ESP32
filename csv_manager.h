#ifndef CSV_MANAGER_H
#define CSV_MANAGER_H

#include <string>

// Appointment CSV setup and shared file name.
void initializeDatabase();
const char *getCsvFileName();

// Appointment record operations. updateRecord deletes when newData is empty.
bool isUnique(const std::string &id);
bool appendRecord(const std::string &data);
std::string searchByID(const std::string &id);
bool updateRecord(const std::string &id, const std::string &newData);

// Simple CSV helper used by appointment and user files.
std::string getFieldAt(const std::string &line, int index);

#endif
