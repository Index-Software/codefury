//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef JSON_UTILS_H
#define JSON_UTILS_H

#pragma once

#include "platform.h"
#include "tools/common/FileIO.h"
#include "utils/FixedString.h"
#include "yyjson/yyjson.h"
#include <float.h>
#include <stdio.h>
#include <string>
#include <vector>

static const size_t s_ErrorBufferSize = 512;

static inline bool Fail(CFixedString& outError, const char* pMessage)
{
	outError = pMessage;

	return false;
}

static inline bool FailValue(
	CFixedString& outError,
	const char* pMessage,
	const std::string& value)
{
	char buffer[s_ErrorBufferSize];
	snprintf(buffer, sizeof(buffer), "%s '%s'", pMessage, value.c_str());
	outError = buffer;

	return false;
}

static inline bool HasDuplicateKeys(yyjson_val* pObject)
{
	std::vector<std::string> keys;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pObject);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		for (size_t i = 0; i < keys.size(); i++)
		{
			if (keys[i] == key)
			{
				return true;
			}
		}

		keys.push_back(key);
	}

	return false;
}

static inline bool ConvertNumber(yyjson_val* pValue, float32& outValue)
{
	if (!yyjson_is_num(pValue))
	{
		return false;
	}

	double value;
	if (yyjson_is_real(pValue))
	{
		value = yyjson_get_real(pValue);
	}
	else if (yyjson_is_uint(pValue))
	{
		value = double(yyjson_get_uint(pValue));
	}
	else
	{
		value = double(yyjson_get_sint(pValue));
	}

	if (value != value || value > double(FLT_MAX) || value < -double(FLT_MAX))
	{
		return false;
	}

	outValue = float32(value);

	return true;
}

static inline bool ConvertString(
	yyjson_val* pValue,
	const char* pDescription,
	size_t maxLength,
	bool allowEmpty,
	std::string& outText,
	CFixedString& outError)
{
	if (!yyjson_is_str(pValue))
	{
		return FailValue(outError, "expected a string for", pDescription);
	}

	outText.assign(yyjson_get_str(pValue), yyjson_get_len(pValue));
	if (!allowEmpty && outText.empty())
	{
		return FailValue(outError, "empty string for", pDescription);
	}
	if (outText.size() > maxLength)
	{
		return FailValue(outError, "string too long for", pDescription);
	}
	if (outText.find('\0') != std::string::npos)
	{
		return FailValue(outError, "embedded NUL in", pDescription);
	}

	return true;
}

static inline bool ReadJsonFile(
	const char* pPath,
	CUtlVector<uint8>& outBytes,
	yyjson_doc*& outDocument,
	CFixedString& outError)
{
	outDocument = CF_NULL;
	if (!ReadFile(pPath, outBytes))
	{
		return Fail(outError, "failed to read file");
	}

	yyjson_read_err readError;
	outDocument = yyjson_read_opts(
		reinterpret_cast<char*>(outBytes.Base()),
		size_t(outBytes.Count()),
		YYJSON_READ_NOFLAG,
		CF_NULL,
		&readError);
	if (!outDocument)
	{
		char buffer[s_ErrorBufferSize];
		snprintf(
			buffer,
			sizeof(buffer),
			"invalid JSON: %s",
			readError.msg ? readError.msg : "parse failed");
		outError = buffer;

		return false;
	}

	return true;
}

#endif // JSON_UTILS_H