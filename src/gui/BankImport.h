/* SPDX-License-Identifier: AGPL-3.0-only */
/* Importing a .syx bank as a folder of individual user patches.  The helpers
 * are GUI-free (except juce::File) so the split/write behaviour is testable. */
#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <string>
#include <vector>

#include "patch/patch.h"

namespace infekt::gui {

struct BankWriteResult {
    juce::File folder;
    std::vector<juce::File> files;
    juce::String error;

    bool ok() const { return folder != juce::File() && error.isEmpty(); }
};

/* Writes 001 <name>.syx, 002 ... into a unique folder below patchesRoot.
 * The optional writer exists for the failure-path test. */
using BankFileWriter = std::function<bool(const juce::File&, const uint8_t*, std::size_t)>;
BankWriteResult writeBankFolder(const std::vector<ParsedPatch>& patches,
                                const juce::File& patchesRoot,
                                const juce::String& bankName,
                                BankFileWriter writer = {});

struct ImportResult {
    enum class Status { none, single, bank, noPatch, unsupportedMulti, error };

    Status status = Status::none;
    std::vector<ParsedPatch> patches;
    std::vector<juce::File> files;
    juce::File folder;
    juce::String error;
};

/* Parses file.  A single patch is only loaded by the caller; a multi-patch
 * file is written out as a folder.  A 0x11 multi dump is reported, not
 * expanded, and creates nothing. */
ImportResult importPatchFile(const juce::File& file, const juce::File& patchesRoot);

juce::String bankPatchFileName(int index, const std::string& patchName);

} // namespace infekt::gui
