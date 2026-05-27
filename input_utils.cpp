#include "input_utils.h"

// Clears the input buffer after cin >> so getline works correctly next.
void clearInput()
{
    std::cin.clear();
    std::cin.ignore(10000, '\n');
}

void readLine(const std::string &prompt, std::string &value)
{
    std::cout << prompt;
    std::getline(std::cin, value);
}

void readInt(const std::string &prompt, int &value)
{
    while (true)
    {
        std::cout << prompt;
        if (std::cin >> value)
        {
            clearInput();
            return;
        }
        std::cout << "  Please enter a valid number.\n";
        clearInput();
    }
}

bool readYesNo(const std::string &prompt)
{
    char ch = 'n';
    std::cout << prompt;
    std::cin >> ch;
    clearInput();
    return (ch == 'Y' || ch == 'y');
}
