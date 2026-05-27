#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "csv_manager.h"
#include "input_utils.h"
#include "users.h"

using namespace std;

// Main data files and ESP32 serial settings.
static const char *DOCTORS_FILE = "doctors.csv";
static const char *ESP32_PORT = "\\\\.\\COM5";
static const char *ESP32_REQUEST = "SEND_KEY\n";
static const char *ESP32_EXPECTED_REPLY = "OLADOC_KEY_123";

// Filled after a successful login — used to filter what each role can see.
static string g_role;
static string g_linkedId; // patient phone OR doctor_id
static string g_name;
// The ESP32 handle stays open while the program runs so COM5 remains locked to this app.
static HANDLE g_esp32 = INVALID_HANDLE_VALUE;
static bool g_esp32Lost = false;

// Console helpers keep screen clearing and pauses consistent across menus.
static void clearScreen()
{
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

static void printHeader(const string &title)
{
    clearScreen();
    cout << "\n  OLADOC\n  " << title << "\n";
    cout << "  ----------------------------------------\n\n";
}

static void pauseScreen()
{
    cout << "\n  [Enter] ";
    string dummy;
    getline(cin, dummy);
}

static bool isBack(const string &s)
{
    return s == "back" || s == "Back" || s == "BACK";
}

// Releases COM5 if it is open.
static void closeESP32()
{
    if (g_esp32 != INVALID_HANDLE_VALUE)
    {
        CloseHandle(g_esp32);
        g_esp32 = INVALID_HANDLE_VALUE;
    }
}

static bool openESP32()
{
    closeESP32();

    // Windows serial ports above COM9 need the "\\\\.\\COMx" format.
    g_esp32 = CreateFileA(ESP32_PORT, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                          OPEN_EXISTING, 0, NULL);
    if (g_esp32 == INVALID_HANDLE_VALUE)
        return false;

    DCB dcbSerialParams = {};
    dcbSerialParams.DCBlength = sizeof(dcbSerialParams);
    if (!GetCommState(g_esp32, &dcbSerialParams))
    {
        closeESP32();
        return false;
    }

    dcbSerialParams.BaudRate = CBR_115200;
    dcbSerialParams.ByteSize = 8;
    dcbSerialParams.StopBits = ONESTOPBIT;
    dcbSerialParams.Parity = NOPARITY;
    dcbSerialParams.fDtrControl = DTR_CONTROL_DISABLE;
    dcbSerialParams.fRtsControl = RTS_CONTROL_DISABLE;

    if (!SetCommState(g_esp32, &dcbSerialParams))
    {
        closeESP32();
        return false;
    }

    COMMTIMEOUTS timeouts = {};
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 500;
    timeouts.ReadTotalTimeoutMultiplier = 10;
    timeouts.WriteTotalTimeoutConstant = 500;
    timeouts.WriteTotalTimeoutMultiplier = 10;

    if (!SetCommTimeouts(g_esp32, &timeouts))
    {
        closeESP32();
        return false;
    }

    // Many ESP32 boards reset when the serial port opens, so give the sketch time to boot.
    Sleep(2500);
    PurgeComm(g_esp32, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return true;
}

// Sends a challenge to the ESP32 and waits for the expected response string.
static bool askESP32ForKey()
{
    if (g_esp32 == INVALID_HANDLE_VALUE)
        return false;

    DWORD errors = 0;
    COMSTAT status = {};
    if (!ClearCommError(g_esp32, &errors, &status))
        return false;

    // Clear old boot messages or previous replies before asking for a fresh key.
    PurgeComm(g_esp32, PURGE_RXCLEAR | PURGE_TXCLEAR);

    DWORD bytesWritten = 0;
    if (!WriteFile(g_esp32, ESP32_REQUEST, strlen(ESP32_REQUEST), &bytesWritten, NULL))
        return false;
    if (bytesWritten != strlen(ESP32_REQUEST))
        return false;

    string reply;
    DWORD start = GetTickCount();
    while (GetTickCount() - start < 1500)
    {
        char buffer[64] = {};
        DWORD bytesRead = 0;
        if (!ReadFile(g_esp32, buffer, sizeof(buffer) - 1, &bytesRead, NULL))
            return false;

        if (bytesRead > 0)
        {
            reply.append(buffer, bytesRead);
            if (reply.find(ESP32_EXPECTED_REPLY) != string::npos)
                return true;
        }

        Sleep(25);
    }

    return false;
}

static bool authorizeWithESP32()
{
    return openESP32() && askESP32ForKey();
}

// Runtime security check. If the board is unplugged, the app stops using the menus.
static bool ensureESP32StillConnected()
{
    if (g_esp32Lost)
        return false;

    if (askESP32ForKey())
        return true;

    g_esp32Lost = true;
    closeESP32();
    clearScreen();
    cout << "\n  [ERROR] ESP32 hardware key was removed or stopped responding.\n";
    cout << "  Plug the ESP32 into COM5 and restart the program.\n";
    pauseScreen();
    return false;
}

// Creates doctors.csv with sample rows if the file is missing.
static void initializeDoctorsFile()
{
    ifstream infile(DOCTORS_FILE);
    if (infile.good())
        return;

    ofstream outfile(DOCTORS_FILE);
    outfile << "doctor_id,name,specialization,city,hospital,in_person_fee,online_fee\n";
    outfile << "D001,Dr Bilal Raza,Dermatologist,Lahore,Shaukat Khanum,2500,1800\n";
    outfile << "D002,Dr Hassan Hussain,Neurologist,Islamabad,Doctors Hospital,3000,2200\n";
    outfile << "D003,Dr Sana Chaudhry,Pediatrician,Multan,Shifa International,2800,2000\n";
}

static string buildAppointmentLine(const string &id, const string &patient,
                                   const string &phone, const string &doctorId,
                                   const string &doctorName, const string &date,
                                   const string &time, const string &mode,
                                   const string &status)
{
    // Keep this order the same as appointments.csv header.
    return id + "," + patient + "," + phone + "," + doctorId + "," + doctorName + "," +
           date + "," + time + "," + mode + "," + status;
}

// Builds APT0001, APT0002, ... and makes sure it is not already taken.
static string generateAppointmentId()
{
    ifstream infile(getCsvFileName());
    int count = 0;
    string line;
    if (infile)
    {
        getline(infile, line);
        while (getline(infile, line))
            if (!line.empty())
                count++;
    }

    int next = count + 1;
    while (true)
    {
        ostringstream id;
        id << "APT";
        if (next < 10)
            id << "000";
        else if (next < 100)
            id << "00";
        else if (next < 1000)
            id << "0";
        id << next;

        string candidate = id.str();
        if (isUnique(candidate))
            return candidate;
        next++;
    }
}

static string findDoctorLine(const string &doctorId)
{
    ifstream infile(DOCTORS_FILE);
    if (!infile)
        return "";

    string line;
    getline(infile, line);
    while (getline(infile, line))
    {
        if (!line.empty() && getFieldAt(line, 0) == doctorId)
            return line;
    }
    return "";
}

// Displays InPerson as user-friendly text without changing the saved CSV value.
static string friendlyMode(const string &mode)
{
    if (mode == "Online")
        return "Online";
    return "In-person";
}

static void displayAppointment(const string &line)
{
    if (line.empty())
    {
        cout << "  Not found.\n";
        return;
    }

    cout << "  ID      : " << getFieldAt(line, 0) << '\n';
    cout << "  Doctor  : " << getFieldAt(line, 4) << '\n';
    cout << "  Patient : " << getFieldAt(line, 1) << '\n';
    cout << "  When    : " << getFieldAt(line, 5) << " at " << getFieldAt(line, 6) << '\n';
    cout << "  Mode    : " << friendlyMode(getFieldAt(line, 7)) << '\n';
    cout << "  Status  : " << getFieldAt(line, 8) << '\n';
}

static bool patientOwns(const string &line)
{
    // Patient ownership is matched by phone number saved in linked_id.
    return getFieldAt(line, 2) == g_linkedId;
}

static bool doctorOwns(const string &line)
{
    // Doctor ownership is matched by doctor_id saved in linked_id.
    return getFieldAt(line, 3) == g_linkedId;
}

// Prints the doctor directory so patients can choose a doctor ID.
static void browseDoctors()
{
    ifstream infile(DOCTORS_FILE);
    if (!infile)
    {
        cout << "  Doctor list unavailable.\n";
        return;
    }

    string line;
    getline(infile, line);
    cout << "  ID     Doctor              Specialty        City\n";
    cout << "  ----   ------------------  ---------------  --------\n";

    while (getline(infile, line))
    {
        if (line.empty())
            continue;
        cout << "  " << getFieldAt(line, 0) << "   "
             << getFieldAt(line, 1) << "  "
             << getFieldAt(line, 2) << "  "
             << getFieldAt(line, 3) << '\n';
    }
}

static void listAppointmentsFiltered(bool patientView, bool doctorView, bool adminView)
{
    ifstream infile(getCsvFileName());
    if (!infile)
    {
        cout << "  Could not read appointments.\n";
        return;
    }

    string line;
    getline(infile, line);
    cout << "  ID        Doctor              Date        Time    Status\n";
    cout << "  --------  ------------------  ----------  ------  --------\n";

    int count = 0;
    while (getline(infile, line))
    {
        if (line.empty())
            continue;

        if (!adminView)
        {
            // Patients and doctors only see rows linked to their account.
            if (patientView && !patientOwns(line))
                continue;
            if (doctorView && !doctorOwns(line))
                continue;
        }

        count++;
        cout << "  " << getFieldAt(line, 0) << "  "
             << getFieldAt(line, 4) << "  "
             << getFieldAt(line, 5) << "  "
             << getFieldAt(line, 6) << "  "
             << getFieldAt(line, 8) << '\n';
    }

    if (count == 0)
        cout << "  (none)\n";
}

static bool isValidTime(const string &time)
{
    // Basic check for HH:MM (length 5, colon in the middle)
    if (time.length() != 5)
        return false;
    if (time[2] != ':')
        return false;
    return true;
}

static void bookAppointmentPatient()
{
    // Booking is created as Pending. A doctor must approve it later.
    cout << "  Pick a doctor ID from the list below.\n\n";
    browseDoctors();
    cout << '\n';

    string doctorId, date, time, modeChoice, mode;
    readLine("  Doctor ID: ", doctorId);
    if (isBack(doctorId))
        return;

    string doctorLine = findDoctorLine(doctorId);
    if (doctorLine.empty())
    {
        cout << "  Invalid doctor ID.\n";
        return;
    }

    readLine("  Date (YYYY-MM-DD): ", date);
    if (isBack(date))
        return;
    readLine("  Time (HH:MM): ", time);
    if (isBack(time))
        return;
    if (!isValidTime(time))
    {
        cout << "  Invalid time format. Please use HH:MM.\n";
        return;
    }

    cout << "  Visit type - 1: In-person  2: Online: ";
    readLine("", modeChoice);
    mode = (modeChoice == "2") ? "Online" : "InPerson";

    string appointmentId = generateAppointmentId();
    string doctorName = getFieldAt(doctorLine, 1);
    string row = buildAppointmentLine(appointmentId, g_name, g_linkedId, doctorId,
                                      doctorName, date, time, mode, "Pending");

    if (appendRecord(row))
        cout << "\n  Booked! Save this ID: " << appointmentId << "  (Pending approval)\n";
    else
        cout << "  Could not save booking.\n";
}

static void searchAppointmentOwned(bool patientView, bool doctorView)
{
    string id;
    readLine("  Appointment ID: ", id);
    string row = searchByID(id);
    if (row.empty())
    {
        cout << "  Not found.\n";
        return;
    }
    if (patientView && !patientOwns(row))
    {
        cout << "  That appointment is not yours.\n";
        return;
    }
    if (doctorView && !doctorOwns(row))
    {
        cout << "  That appointment is not under your schedule.\n";
        return;
    }
    cout << '\n';
    displayAppointment(row);
}

static void cancelAppointmentOwned(bool patientView, bool doctorView)
{
    string id;
    readLine("  Appointment ID: ", id);
    string row = searchByID(id);
    if (row.empty())
    {
        cout << "  Not found.\n";
        return;
    }
    if (patientView && !patientOwns(row))
    {
        cout << "  Not allowed.\n";
        return;
    }
    if (doctorView && !doctorOwns(row))
    {
        cout << "  Not allowed.\n";
        return;
    }
    if (getFieldAt(row, 8) == "Completed")
    {
        cout << "  Already completed — cannot cancel.\n";
        return;
    }

    if (!readYesNo("  Cancel this appointment? (Y/N): "))
        return;

    if (updateRecord(id, ""))
        cout << "  Cancelled.\n";
    else
        cout << "  Error while cancelling.\n";
}

static bool setAppointmentStatus(const string &id, const string &newStatus)
{
    string row = searchByID(id);
    if (row.empty())
        return false;

    string newRow = buildAppointmentLine(getFieldAt(row, 0), getFieldAt(row, 1),
                                         getFieldAt(row, 2), getFieldAt(row, 3),
                                         getFieldAt(row, 4), getFieldAt(row, 5),
                                         getFieldAt(row, 6), getFieldAt(row, 7), newStatus);
    return updateRecord(id, newRow);
}

static void doctorApproveAppointment()
{
    // Doctors can only approve appointments assigned to their own doctor_id.
    string id;
    readLine("  Appointment ID: ", id);
    string row = searchByID(id);
    if (row.empty() || !doctorOwns(row))
    {
        cout << "  Not found or not your patient.\n";
        return;
    }

    string status = getFieldAt(row, 8);
    if (status == "Completed")
    {
        cout << "  Already completed.\n";
        return;
    }
    if (status == "Approved")
    {
        cout << "  Already approved.\n";
        return;
    }

    if (setAppointmentStatus(id, "Approved"))
        cout << "  Approved. Patient can check in on visit day.\n";
    else
        cout << "  Could not update.\n";
}

static void patientCheckIn()
{
    // Check-in completes only an approved appointment owned by the logged-in patient.
    string id;
    readLine("  Appointment ID: ", id);
    string row = searchByID(id);
    if (row.empty())
    {
        cout << "  Not found.\n";
        return;
    }
    if (!patientOwns(row))
    {
        cout << "  Not your appointment.\n";
        return;
    }

    string status = getFieldAt(row, 8);
    if (status == "Completed")
    {
        cout << "  Already checked in.\n";
        return;
    }
    if (status != "Approved")
    {
        cout << "  Doctor must approve first (current: " << status << ").\n";
        return;
    }

    cout << "  " << getFieldAt(row, 4) << " — " << getFieldAt(row, 5) << " "
         << getFieldAt(row, 6) << '\n';

    if (!readYesNo("  Check in now? (Y/N): "))
        return;

    if (setAppointmentStatus(id, "Completed"))
        cout << "  Visit marked as completed.\n";
    else
        cout << "  Check-in failed.\n";
}

static void registerPatientMenu()
{
    string name, email, password, phone;
    readLine("  Full name: ", name);
    readLine("  Email: ", email);
    if (isBack(email))
        return;
    readLine("  Password: ", password);
    readLine("  Phone: ", phone);

    if (!isEmailUnique(email))
    {
        cout << "  Email already in use.\n";
        return;
    }

    if (registerPatient(name, email, password, phone))
        cout << "  Account created. Please login.\n";
    else
        cout << "  Registration failed.\n";
}

static bool loginMenu()
{
    string email, password, role, linkedId, name;

    int attempts = 0;
    while (attempts < 3)
    {
        readLine("  Email: ", email);
        if (isBack(email))
            return false;

        readLine("  Password: ", password);

        int status = loginUser(email, password, role, linkedId, name);

        if (status == 0)
        {
            g_role = role;
            g_linkedId = linkedId;
            g_name = name;
            cout << "\n  Hello, " << g_name << "!\n";
            pauseScreen();
            return true;
        }
        else if (status == -1)
        {
            cout << "  Error: Email and Password cannot be empty.\n\n";
        }
        else if (status == 1)
        {
            cout << "  Error: User does not exist. Please check your email or register.\n\n";
        }
        else if (status == 2)
        {
            cout << "  Error: Incorrect password.\n\n";
        }

        attempts++;
        if (attempts < 3)
            cout << "  You have " << (3 - attempts) << " attempt(s) remaining.\n";
    }

    cout << "  Maximum login attempts reached. Returning to main menu.\n";
    pauseScreen();
    return false;
}

static void patientMenu()
{
    bool active = true;
    while (active)
    {
        // Re-check the hardware key before showing each menu screen.
        if (!ensureESP32StillConnected())
            return;

        printHeader("Patient");
        cout << "  Hi, " << g_name << "\n\n";
        cout << "  1. Book appointment\n";
        cout << "  2. My appointments\n";
        cout << "  3. View appointment\n";
        cout << "  4. Check in\n";
        cout << "  5. Cancel appointment\n";
        cout << "  6. Doctors list\n";
        cout << "  0. Logout\n\n";
        cout << "  Choice: ";

        int choice = 0;
        if (!(cin >> choice))
        {
            clearInput();
            continue;
        }
        clearInput();

        switch (choice)
        {
        case 1:
            bookAppointmentPatient();
            pauseScreen();
            break;
        case 2:
            listAppointmentsFiltered(true, false, false);
            pauseScreen();
            break;
        case 3:
            searchAppointmentOwned(true, false);
            pauseScreen();
            break;
        case 4:
            patientCheckIn();
            pauseScreen();
            break;
        case 5:
            cancelAppointmentOwned(true, false);
            pauseScreen();
            break;
        case 6:
            browseDoctors();
            pauseScreen();
            break;
        case 0:
            active = false;
            break;
        default:
            cout << "  Invalid choice.\n";
            pauseScreen();
            break;
        }
    }
}

static void doctorMenu()
{
    bool active = true;
    while (active)
    {
        // Re-check the hardware key before showing each menu screen.
        if (!ensureESP32StillConnected())
            return;

        printHeader("Doctor");
        cout << "  Dr. " << g_name << "\n\n";
        cout << "  1. My schedule\n";
        cout << "  2. Approve request\n";
        cout << "  3. View appointment\n";
        cout << "  4. Cancel appointment\n";
        cout << "  0. Logout\n\n";
        cout << "  Choice: ";

        int choice = 0;
        if (!(cin >> choice))
        {
            clearInput();
            continue;
        }
        clearInput();

        switch (choice)
        {
        case 1:
            listAppointmentsFiltered(false, true, false);
            pauseScreen();
            break;
        case 2:
            doctorApproveAppointment();
            pauseScreen();
            break;
        case 3:
            searchAppointmentOwned(false, true);
            pauseScreen();
            break;
        case 4:
            cancelAppointmentOwned(false, true);
            pauseScreen();
            break;
        case 0:
            active = false;
            break;
        default:
            cout << "  Invalid choice.\n";
            pauseScreen();
            break;
        }
    }
}

static void adminMenu()
{
    bool active = true;
    while (active)
    {
        // Re-check the hardware key before showing each menu screen.
        if (!ensureESP32StillConnected())
            return;

        printHeader("Admin");
        cout << "  1. All appointments\n";
        cout << "  2. View appointment\n";
        cout << "  3. Doctors list\n";
        cout << "  0. Logout\n\n";
        cout << "  Choice: ";

        int choice = 0;
        if (!(cin >> choice))
        {
            clearInput();
            continue;
        }
        clearInput();

        switch (choice)
        {
        case 1:
            listAppointmentsFiltered(false, false, true);
            pauseScreen();
            break;
        case 2:
        {
            string id;
            readLine("  Appointment ID: ", id);
            cout << '\n';
            displayAppointment(searchByID(id));
            pauseScreen();
            break;
        }
        case 3:
            browseDoctors();
            pauseScreen();
            break;
        case 0:
            active = false;
            break;
        default:
            cout << "  Invalid choice.\n";
            pauseScreen();
            break;
        }
    }
}

static void runRoleMenu()
{
    if (g_role == "patient")
        patientMenu();
    else if (g_role == "doctor")
        doctorMenu();
    else if (g_role == "admin")
        adminMenu();
}
int main()
{
    clearScreen();
    cout << "  Checking for hardware security key...\n";

    // 1. Hardware check. The app does not continue unless the ESP32 replies correctly.
    if (!authorizeWithESP32())
    {
        closeESP32();
        cout << "\n  [ERROR] Hardware key not found or invalid.\n";
        cout << "  Make sure the ESP32 is plugged in as COM5.\n";
        system("pause");
        return 0;
    }

    // 2. Initialize CSV files only after the hardware key is accepted.
    initializeDatabase();
    initializeDoctorsFile();
    initializeUsersFile();

    // 3. Start the main application loop.
    bool running = true;
    while (running)
    {
        // If COM5 disappears during use, stop the program.
        if (!ensureESP32StillConnected())
            break;

        printHeader("Welcome");
        cout << "  1. Login\n";
        cout << "  2. New patient account\n";
        cout << "  0. Exit\n\n";
        cout << "  Choice: ";

        int choice = 0;
        if (!(cin >> choice))
        {
            clearInput();
            continue;
        }
        clearInput();

        switch (choice)
        {
        case 1:
            if (loginMenu())
                runRoleMenu();
            break;
        case 2:
            printHeader("Register");
            registerPatientMenu();
            pauseScreen();
            break;
        case 0:
            running = false;
            break;
        default:
            cout << "  Invalid choice.\n";
            pauseScreen();
            break;
        }
    }
    clearScreen();
    closeESP32();
    cout << "\n  Goodbye.\n\n";
    return 0;
}
