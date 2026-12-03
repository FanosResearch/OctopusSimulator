#ifndef ADDRESS_MAPPING_H
#define ADDRESS_MAPPING_H

#include <vector>
#include <map>
#include <iostream>
#include "Request.h"

namespace MCsim
{
	class AddressMapping
	{
	public:
		AddressMapping(const std::string &format, const unsigned int (&memTable)[6], bool xorBankHash = false, bool flatBankGroups = false);
		void addressMapping(Request *request);
		unsigned int lowestBitsValue(unsigned int bank, unsigned int bits);

	private:
		std::vector<std::pair<unsigned int, unsigned int>> decodeIndex;
		bool bankXor = false; // CLASP revision: ini key BankHash=XOR
		unsigned int bankBits = 0;
		bool flatBG = false;          // CLASP revision: ini key BankGroups=FLAT (bank index = BG * banksPerGroup + bank)
		unsigned int bgBits = 0;
		unsigned log2(unsigned num_value)
		{
			unsigned logbase2 = 0;
			unsigned value = num_value;
			unsigned orig = value;
			value >>= 1;
			while (value > 0)
			{
				value >>= 1;
				logbase2++;
			}
			if ((unsigned)1 << logbase2 < orig)
				logbase2++;
			return logbase2;
		}
	};
} // namespace MCsim

#endif /* ADDRESS_MAPPING_H */
