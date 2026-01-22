#pragma once

// Returns true if the token at index is currently within the players' FOV region.
// If the index is out of range or no FOV is active, this returns true by default.
bool App_TokenIsInFov(int index);
