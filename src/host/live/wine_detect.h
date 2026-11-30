#pragma once
// Whether the program runs under Wine (Proton is Wine): Wine's ntdll exports `wine_get_version`, which Windows' does not (the way Wine documents for a program to tell, and the one Proton-aware
// programs use). The one Windows call of the question, so it is here and not in the pacing choice (`PacingRequest::underWine`).

namespace kamata::host::live {

bool runningUnderWine();

}  // namespace kamata::host::live
