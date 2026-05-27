#ifndef USERS_H
#define USERS_H

#include <string>

// Creates users.csv with demo users if it is missing.
void initializeUsersFile();

// Registration helpers for patient accounts.
bool isEmailUnique(const std::string &email);
bool registerPatient(const std::string &name, const std::string &email, const std::string &password, const std::string &phone);

// Returns 0 for success, -1 for empty input, 1 for missing user, and 2 for wrong password.
int loginUser(const std::string &email, const std::string &password, std::string &role, std::string &linkedId, std::string &name);

#endif
