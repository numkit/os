// src/table_format.cpp
//
// Console table builder and human-readable byte/duration formatters for numkit/os.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/utf8.h>

namespace numkit::os::detail {

namespace {

keel::usize displayWidth(keel::StringRef s) noexcept
{
    keel::usize count = 0u;
    for (keel::usize i = 0u; i < s.size(); ++i) {
        if ((keel::as<keel::u8>(s[i]) & 0xC0u) != 0x80u)
            ++count;
    }
    return count;
}

void appendSpaces(keel::String &out, keel::usize count)
{
    for (keel::usize i = 0u; i < count; ++i)
        out.push_back(' ');
}

} // namespace

keel::String formatBytesHuman(keel::u64 bytes, keel::Allocator *mr)
{
    keel::Allocator *a = mr ? mr : keel::default_allocator();
    if (bytes < 1024ULL)
        return keel::format_alloc(a, "{} B", bytes);
    const keel::f64 kib = keel::as<keel::f64>(bytes) / 1024.0;
    if (kib < 1024.0)
        return keel::format_alloc(a, "{:.1f} KiB", kib);
    const keel::f64 mib = kib / 1024.0;
    if (mib < 1024.0)
        return keel::format_alloc(a, "{:.1f} MiB", mib);
    const keel::f64 gib = mib / 1024.0;
    if (gib < 1024.0)
        return keel::format_alloc(a, "{:.2f} GiB", gib);
    const keel::f64 tib = gib / 1024.0;
    return keel::format_alloc(a, "{:.2f} TiB", tib);
}

keel::String formatDurationMs(keel::u64 ms, keel::Allocator *mr)
{
    keel::Allocator *a = mr ? mr : keel::default_allocator();
    const keel::u64 totalSec = ms / 1000ULL;
    const keel::u64 days = totalSec / 86400ULL;
    const keel::u64 hours = (totalSec % 86400ULL) / 3600ULL;
    const keel::u64 mins = (totalSec % 3600ULL) / 60ULL;
    const keel::u64 secs = totalSec % 60ULL;
    if (days > 0ULL)
        return keel::format_alloc(a, "{}d {:02}h {:02}m {:02}s", days, hours, mins, secs);
    if (hours > 0ULL)
        return keel::format_alloc(a, "{}h {:02}m {:02}s", hours, mins, secs);
    return keel::format_alloc(a, "{}m {:02}s", mins, secs);
}

TableFormatter::TableFormatter(keel::Allocator *mr)
    : mr_(mr ? mr : keel::default_allocator())
    , headers_(mr_)
    , rightAlign_(mr_)
    , rows_(mr_)
{}

void TableFormatter::setHeaders(keel::ArrayRef<keel::StringRef> headers, keel::ArrayRef<bool> rightAlign)
{
    headers_.clear();
    rightAlign_.clear();
    headers_.reserve(headers.size());
    rightAlign_.reserve(headers.size());
    for (keel::usize i = 0u; i < headers.size(); ++i) {
        headers_.push_back(keel::String::from(headers[i], mr_));
        rightAlign_.push_back(i < rightAlign.size() ? rightAlign[i] : false);
    }
}

void TableFormatter::addRow(keel::ArrayRef<keel::StringRef> cells)
{
    keel::Array<keel::String> row(mr_);
    const keel::usize cols = headers_.empty() ? cells.size() : headers_.size();
    row.reserve(cols);
    for (keel::usize i = 0u; i < cols; ++i) {
        const keel::StringRef s = (i < cells.size()) ? cells[i] : keel::StringRef{};
        row.push_back(keel::String::from(s, mr_));
    }
    rows_.push_back(keel::move(row));
}

keel::String TableFormatter::render() const
{
    const keel::usize ncols = headers_.size();
    if (ncols == 0u)
        return keel::String(mr_);

    keel::ArenaTemp scratch = keel::get_scratch(mr_);
    keel::Array<keel::usize> widths(ncols, keel::usize{0}, scratch.allocator());
    for (keel::usize c = 0u; c < ncols; ++c)
        widths[c] = displayWidth(headers_[c].as_ref());
    for (keel::usize r = 0u; r < rows_.size(); ++r) {
        for (keel::usize c = 0u; c < ncols && c < rows_[r].size(); ++c) {
            const keel::usize w = displayWidth(rows_[r][c].as_ref());
            if (w > widths[c]) widths[c] = w;
        }
    }

    keel::String out(mr_);
    auto emitRow = [&](const keel::Array<keel::String> &cells) {
        for (keel::usize c = 0u; c < ncols; ++c) {
            if (c > 0u) out.append("  ");
            const keel::StringRef cell = (c < cells.size()) ? cells[c].as_ref() : keel::StringRef{};
            const keel::usize w = displayWidth(cell);
            const keel::usize pad = (widths[c] > w) ? (widths[c] - w) : 0u;
            const bool right = (c < rightAlign_.size()) && rightAlign_[c];
            if (right) {
                appendSpaces(out, pad);
                out.append(cell);
            } else {
                out.append(cell);
                if (c + 1u < ncols)
                    appendSpaces(out, pad);
            }
        }
        out.push_back('\n');
    };

    emitRow(headers_);
    for (keel::usize c = 0u; c < ncols; ++c) {
        if (c > 0u) out.append("  ");
        for (keel::usize k = 0u; k < widths[c]; ++k)
            out.push_back('-');
    }
    out.push_back('\n');

    for (keel::usize r = 0u; r < rows_.size(); ++r)
        emitRow(rows_[r]);
    return out;
}

} // namespace numkit::os::detail
