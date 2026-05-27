#include "users.h"

#include <fstream>
#include <sstream>

#include "csv_manager.h"

static const char *USERS_FILE = "users.csv";

// Seeds a few demo accounts the first time the program runs.
void initializeUsersFile()
{
    std::ifstream infile(USERS_FILE);
    if (infile.good())
        return;

    std::ofstream outfile(USERS_FILE);
    outfile << "user_id,role,name,email,password,linked_id\n";
    outfile << "P001,patient,Sara Khan,sara@example.com,Pat0001@Bb,923301234567\n";
    outfile << "P002,patient,Ali Ahmed,ali@example.com,Pat0002@Bb,923309876543\n";
    outfile << "D001,doctor,Dr Bilal Raza,dr.bilal@example.com,Doc0001@Aa,D001\n";
    outfile << "D003,doctor,Dr Sana Chaudhry,dr.sana@example.com,Doc0003@Aa,D003\n";
}

bool isEmailUnique(const std::string &email)
{
    std::ifstream infile(USERS_FILE);
    if (!infile)
        return true;

    std::string line;
    std::getline(infile, line);
    while (std::getline(infile, line))
    {
        if (line.empty())
            continue;
        if (getFieldAt(line, 3) == email)
            return false;
    }
    return true;
}

// New patients are appended to users.csv; linked_id holds their phone for appointment matching.
bool registerPatient(const std::string &name, const std::string &email,
                     const std::string &password, const std::string &phone)
{
    if (!isEmailUnique(email))
        return false;

    std::ifstream infile(USERS_FILE);
    int count = 0;
    std::string line;
    if (infile)
    {
        std::getline(infile, line);
        while (std::getline(infile, line))
            if (!line.empty())
                count++;
    }

    // Patient IDs are generated from the current row count: P001, P002, ...
    std::ostringstream row;
    row << "P";
    if (count + 1 < 10)
        row << "00";
    else if (count + 1 < 100)
        row << "0";
    row << (count + 1) << ",patient," << name << "," << email << "," << password << "," << phone;

    std::ofstream outfile(USERS_FILE, std::ios::app);
    if (!outfile)
        return false;
    outfile << row.str() << '\n';
    return true;
}

// Returns 0 on success, 1 if user not found, 2 for wrong password, -1 for empty input.
int loginUser(const std::string &email, const std::string &password,
              std::string &role, std::string &linkedId, std::string &name)
{
    if (email.empty() || password.empty())
        return -1; // Empty fields

    if (email == "admin")
    {
        // Admin is a built-in account, not stored in users.csv.
        if (password == "admin")
        {
            role = "admin";
            linkedId = "";
            name = "Admin";
            return 0; // Success
        }
        return 2; // Incorrect password for admin
    }

    std::ifstream infile(USERS_FILE);
    if (!infile)
        return 1; // File missing, treat as not found

    std::string line;
    std::getline(infile, line); // Skip header
    while (std::getline(infile, line))
    {
        if (line.empty())
            continue;

        if (getFieldAt(line, 3) == email)
        {
            if (getFieldAt(line, 4) == password)
            {
                role = getFieldAt(line, 1);
                name = getFieldAt(line, 2);
                linkedId = getFieldAt(line, 5);
                return 0; // Success
            }
            return 2; // User found, but wrong password
        }
    }

    return 1; // Loop finished without finding the email, user not found
}
