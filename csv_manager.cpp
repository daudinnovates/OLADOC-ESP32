#include "csv_manager.h"

#include <cstdio>
#include <fstream>

// All appointment records live in this single file.
static const char *CSV_FILE = "appointments.csv";
static const char *CSV_HEADER =
    "appointment_id,patient_name,patient_phone,doctor_id,doctor_name,date,time,mode,status";

const char *getCsvFileName()
{
    return CSV_FILE;
}

// Creates the CSV with column headers if the file does not exist yet.
void initializeDatabase()
{
    std::ifstream infile(CSV_FILE);
    if (!infile.good())
    {
        std::ofstream outfile(CSV_FILE);
        outfile << CSV_HEADER << '\n';
        return;
    }

    std::string firstLine;
    std::getline(infile, firstLine);
    infile.close();

    // File exists but is empty — rewrite header so future reads do not break.
    if (firstLine.empty())
    {
        std::ofstream outfile(CSV_FILE, std::ios::trunc);
        outfile << CSV_HEADER << '\n';
    }
}

// Pulls one comma-separated field from a row (no quoted-field support; keep inputs simple).
std::string getFieldAt(const std::string &line, int columnIndex)
{
    if (columnIndex < 0)
        return "";

    std::string field;
    int currentColumn = 0;

    for (size_t i = 0; i <= line.size(); ++i)
    {
        if (i == line.size() || line[i] == ',')
        {
            if (currentColumn == columnIndex)
                return field;
            field.clear();
            currentColumn++;
        }
        else
            field += line[i];
    }

    return "";
}

// Used before booking: appointment IDs must not repeat.
bool isUnique(const std::string &id)
{
    if (id.empty())
        return false;

    std::ifstream infile(CSV_FILE);
    if (!infile)
        return true;

    std::string line;
    std::getline(infile, line); // skip header

    while (std::getline(infile, line))
    {
        if (line.empty())
            continue;
        if (getFieldAt(line, 0) == id)
            return false;
    }

    return true;
}

// Adds a full CSV row at the end of the file (Write operation).
bool appendRecord(const std::string &data)
{
    if (data.empty())
        return false;

    initializeDatabase();
    std::ofstream outfile(CSV_FILE, std::ios::app);
    if (!outfile)
        return false;

    outfile << data << '\n';
    return true;
}

// Sequential search by appointment_id (column 0).
std::string searchByID(const std::string &id)
{
    if (id.empty())
        return "";

    std::ifstream infile(CSV_FILE);
    if (!infile)
        return "";

    std::string line;
    std::getline(infile, line);

    while (std::getline(infile, line))
    {
        if (line.empty())
            continue;
        if (getFieldAt(line, 0) == id)
            return line;
    }

    return "";
}

// Rewrites the file through a temp copy so updates/deletes stay safe if the program stops mid-write.
// Pass empty newData to delete the matching row.
bool updateRecord(const std::string &id, const std::string &newData)
{
    std::ifstream infile(CSV_FILE);
    if (!infile)
        return false;

    std::string tempFile = std::string(CSV_FILE) + ".tmp";
    std::ofstream outfile(tempFile, std::ios::trunc);
    if (!outfile)
        return false;

    std::string line;
    bool found = false;

    if (std::getline(infile, line))
        outfile << line << '\n';

    while (std::getline(infile, line))
    {
        if (!found && getFieldAt(line, 0) == id)
        {
            found = true;
            if (!newData.empty())
                outfile << newData << '\n';
            continue;
        }
        outfile << line << '\n';
    }

    infile.close();
    outfile.close();

    if (!found)
    {
        std::remove(tempFile.c_str());
        return false;
    }

    std::remove(CSV_FILE);
    std::rename(tempFile.c_str(), CSV_FILE);
    return true;
}
