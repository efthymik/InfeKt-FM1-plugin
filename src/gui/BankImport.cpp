/* SPDX-License-Identifier: AGPL-3.0-only */
#include "BankImport.h"

#include "AppSettings.h"

#include <utility>

namespace infekt::gui {

juce::String bankPatchFileName(int index, const std::string& patchName)
{
    auto name = paths::safeFileName(juce::String(patchName));
    if (name.isEmpty())
        name = "Untitled";
    return juce::String(index + 1).paddedLeft('0', 3) + " " + name + ".syx";
}

BankWriteResult writeBankFolder(const std::vector<ParsedPatch>& patches,
                                const juce::File& patchesRoot,
                                const juce::String& bankName,
                                BankFileWriter writer)
{
    BankWriteResult result;
    if (patches.empty()) {
        result.error = "No patches";
        return result;
    }
    if (!patchesRoot.createDirectory()) {
        result.error = "Could not create " + patchesRoot.getFullPathName();
        return result;
    }
    if (!writer)
        writer = [](const juce::File& file, const uint8_t* data, std::size_t size) {
            return paths::writeFileAtomically(file, data, size);
        };

    auto base = paths::safeFileName(bankName);
    if (bankName.trim().isEmpty())
        base = "Bank";

    auto folder = patchesRoot.getChildFile(base);
    for (int n = 2; folder.exists(); ++n)
        folder = patchesRoot.getChildFile(base + " (" + juce::String(n) + ")");

    /* Build in a temporary folder and rename only when every patch is on
     * disk: a failed import must not leave a partial bank behind. */
    auto temp = folder.getSiblingFile(folder.getFileName() + ".tmp");
    for (int n = 2; temp.exists(); ++n)
        temp = folder.getSiblingFile(folder.getFileName() + ".tmp-" + juce::String(n));
    if (!temp.createDirectory()) {
        result.error = "Could not create " + temp.getFullPathName();
        return result;
    }

    std::vector<juce::File> files;
    for (std::size_t i = 0; i < patches.size(); ++i) {
        const auto name = bankPatchFileName(static_cast<int>(i), patches[i].patch.name());
        const auto file = temp.getChildFile(name);
        const auto bytes = PatchFile::writeSingle(patches[i], true);
        if (!writer(file, bytes.data(), bytes.size())) {
            temp.deleteRecursively();
            result.error = "Could not write " + name;
            return result;
        }
        files.push_back(folder.getChildFile(name));
    }

    if (!temp.moveFileTo(folder)) {
        temp.deleteRecursively();
        result.error = "Could not create " + folder.getFullPathName();
        return result;
    }

    result.folder = folder;
    result.files = std::move(files);
    return result;
}

ImportResult importPatchFile(const juce::File& file, const juce::File& patchesRoot)
{
    ImportResult result;
    juce::MemoryBlock data;
    if (!file.loadFileAsData(data)) {
        result.status = ImportResult::Status::error;
        result.error = "Could not read " + file.getFileName();
        return result;
    }

    const auto parsed = PatchFile::parse(
        static_cast<const uint8_t*>(data.getData()),
        static_cast<std::size_t>(data.getSize()), file.getFileName().toStdString());

    if (parsed.patches.size() == 1) {
        result.status = ImportResult::Status::single;
        result.patches = parsed.patches;
        return result;
    }

    if (parsed.patches.size() > 1) {
        const auto written = writeBankFolder(parsed.patches, patchesRoot, file.getFileNameWithoutExtension());
        if (!written.ok()) {
            result.status = ImportResult::Status::error;
            result.error = written.error;
            return result;
        }
        result.status = ImportResult::Status::bank;
        result.patches = parsed.patches;
        result.files = written.files;
        result.folder = written.folder;
        return result;
    }

    if (parsed.multi) {
        result.status = ImportResult::Status::unsupportedMulti;
        return result;
    }

    result.status = ImportResult::Status::noPatch;
    return result;
}

} // namespace infekt::gui
