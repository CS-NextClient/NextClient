#pragma once

// cl_cvar_sandbox.cpp
bool CL_IsServerControlledCvar(const char* name);
void CL_CvarsSandboxInit();
void CL_CvarsSandboxClear();
void CL_CvarsSandboxShutdown();
