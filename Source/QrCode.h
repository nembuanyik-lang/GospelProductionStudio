#pragma once

#include <vector>
#include <string>

//==============================================================================
//  A small QR code maker (byte mode, error correction level M, versions 1-10),
//  for the phone remote's "scan me" code. modules[y][x]: true = dark.
//==============================================================================
namespace QrCode
{
    std::vector<std::vector<bool>> make (const std::string& text);   // empty if the text is too long
}
