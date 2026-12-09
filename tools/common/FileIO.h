//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FILE_IO_H
#define FILE_IO_H

#pragma once

#include "platform.h"
#include "utils/UtlVector.h"
#include <filesystem>
#include <stdio.h>

static inline int Fail(const char* pPath, const char* pReason)
{
	fprintf(stderr, "error: %s: %s\n", pPath, pReason);

	return 1;
}

static inline bool ReadFile(const char* pPath, CUtlVector<uint8>& outBytes)
{
	FILE* pFile = fopen(pPath, "rb");
	if (!pFile)
	{
		return false;
	}

	if (fseek(pFile, 0, SEEK_END) != 0)
	{
		fclose(pFile);

		return false;
	}

	const long size = ftell(pFile);
	if (size <= 0 || size > 0x7fffffff || fseek(pFile, 0, SEEK_SET) != 0)
	{
		fclose(pFile);

		return false;
	}

	outBytes.SetCount(int32(size));
	const bool isRead = fread(
		outBytes.Base(),
		1,
		size_t(size),
		pFile) == size_t(size);
	fclose(pFile);

	return isRead;
}

static inline bool WriteFile(const char* pPath, const CUtlVector<uint8>& bytes)
{
	std::filesystem::path outputPath(pPath);
	std::error_code error;
	if (outputPath.has_parent_path())
	{
		std::filesystem::create_directories(outputPath.parent_path(), error);
		if (error)
		{
			return false;
		}
	}

	FILE* pFile = fopen(pPath, "wb");
	if (!pFile)
	{
		return false;
	}

	const bool isWritten = fwrite(
		bytes.Base(),
		1,
		size_t(bytes.Count()),
		pFile) == size_t(bytes.Count());
	const bool isClosed = fclose(pFile) == 0;

	return isWritten && isClosed;
}

#endif // FILE_IO_H