#pragma once
#include <Windows.h>

#include <iostream>

 
bool install_driver(const wchar_t* drvPath, const wchar_t* serviceName)
{
	
	SC_HANDLE schSCManager = OpenSCManagerW(
		NULL,												
		NULL,												
		SC_MANAGER_ALL_ACCESS);		
	if (schSCManager == NULL)
	{
		std::cout << "[*] ´íÎóÂë : [ " << GetLastError() << " ] " << std::endl;
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	SC_HANDLE schService = CreateServiceW(
		schSCManager,									
		serviceName,										
		serviceName,										
		SERVICE_ALL_ACCESS,						
		SERVICE_KERNEL_DRIVER,				
		SERVICE_DEMAND_START,				
		SERVICE_ERROR_IGNORE,					
		drvPath,												
		NULL,													
		NULL,													
		NULL,													
		NULL,													
		NULL);													
	if (schService == NULL)
	{
		std::cout << "[*] ´íÎóÂë : [ " << GetLastError() << " ] " << std::endl;
		CloseServiceHandle(schService);
		CloseServiceHandle(schSCManager);
		return false;
	}

	CloseServiceHandle(schService);
	CloseServiceHandle(schSCManager);
	return true;
}

 
bool start_driver(const wchar_t* serviceName)
{
	
	SC_HANDLE schSCManager = OpenSCManagerW(
		NULL,													
		NULL,													
		SC_MANAGER_ALL_ACCESS);			
	if (schSCManager == NULL)
	{
		std::cout << "[*] ´íÎóÂë : [ " << GetLastError() << " ] " << std::endl;
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	SC_HANDLE hs = OpenServiceW(
		schSCManager,						
		serviceName,							
		SERVICE_ALL_ACCESS);			
	if (hs == NULL)
	{
		std::cout << "[*] ´íÎóÂë : [ " << GetLastError() << " ] " << std::endl;
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	if (StartServiceW(hs, 0, 0) == 0)
	{
		std::cout << "[*] ´íÎóÂë : [ " << GetLastError() << " ] " << std::endl;
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	CloseServiceHandle(hs);
	CloseServiceHandle(schSCManager);
	return true;
}

 
bool stop_driver(const wchar_t* serviceName)
{
	
	SC_HANDLE schSCManager = OpenSCManagerW(
		NULL,												
		NULL,												
		SC_MANAGER_ALL_ACCESS);		
	if (schSCManager == NULL)
	{
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	SC_HANDLE hs = OpenServiceW(
		schSCManager,							
		serviceName,								
		SERVICE_ALL_ACCESS);				
	if (hs == NULL)
	{
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	SERVICE_STATUS status;
	if (QueryServiceStatus(hs, &status) == 0)
	{
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	if (status.dwCurrentState != SERVICE_STOPPED && status.dwCurrentState != SERVICE_STOP_PENDING)
	{
		
		if (ControlService(
			hs,												
			SERVICE_CONTROL_STOP,       
			&status										
		) == 0)
		{
			CloseServiceHandle(hs);
			CloseServiceHandle(schSCManager);
			return false;
		}

		
		int timeOut = 0;
		while (status.dwCurrentState != SERVICE_STOPPED)
		{
			timeOut++;
			QueryServiceStatus(hs, &status);
			Sleep(50);
		}

		if (timeOut > 80)
		{
			CloseServiceHandle(hs);
			CloseServiceHandle(schSCManager);
			return false;
		}
	}

	CloseServiceHandle(hs);
	CloseServiceHandle(schSCManager);
	return true;
}

 
bool unload_driver(const wchar_t* serviceName)
{
	
	SC_HANDLE schSCManager = OpenSCManagerW(
		NULL,												
		NULL,												
		SC_MANAGER_ALL_ACCESS);		
	if (schSCManager == NULL)
	{
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	SC_HANDLE hs = OpenServiceW(
		schSCManager,						
		serviceName,							
		SERVICE_ALL_ACCESS);			
	if (hs == NULL)
	{
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	
	if (DeleteService(hs) == 0)
	{
		CloseServiceHandle(hs);
		CloseServiceHandle(schSCManager);
		return false;
	}

	CloseServiceHandle(hs);
	CloseServiceHandle(schSCManager);
	return TRUE;
}

 
bool start_install_driver(const wchar_t* drvPath, const wchar_t* serviceName, bool uninstall = false)
{
	
	if (uninstall)
	{
		stop_driver(serviceName);
		unload_driver(serviceName);
	}

	
	return install_driver(drvPath, serviceName) && start_driver(serviceName);
}