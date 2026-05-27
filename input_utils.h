#ifndef INPUT_UTILS_H
#define INPUT_UTILS_H

#include <iostream>
#include <string>

// Shared console input helpers used by all menus.
void clearInput();
void readLine(const std::string &prompt, std::string &value);
void readInt(const std::string &prompt, int &value);
bool readYesNo(const std::string &prompt);

#endif
