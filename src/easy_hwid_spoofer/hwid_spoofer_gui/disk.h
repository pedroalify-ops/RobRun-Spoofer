#pragma once
#include "serial.h"

#include <vector>
#include <map>
#include <string>


bool change_serial_number(char drive, DWORD serial);


std::map<char, unsigned long> get_disk_all_drive_serial();
