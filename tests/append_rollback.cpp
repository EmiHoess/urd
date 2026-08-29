#include <urd/types/struct_container.hpp>

#include <cstddef>
#include <expected>

struct row {
    int first, second, third;
};

enum class append_error { rejected_column };

bool check_rollback(std::size_t failed_column) {
    urd::v2::dynamic_container<row> rows;
    rows.push_back({7, 8, 9});

    std::size_t attempts = 0;
    auto append = [&]<std::size_t index>(auto& column) -> std::expected<void, append_error> {
        ++attempts;
        if (index == failed_column)
            return std::unexpected(append_error::rejected_column);
        column.push_back(static_cast<int>(index + 1));
        return {};
    };
    auto result = urd::v2::detail::append_columns<rows.field_count>(rows.storage, append);
    if (result || result.error() != append_error::rejected_column || attempts != failed_column + 1)
        return false;
    if (rows.size() != 1 || rows.get<1>().size() != 1 || rows.get<2>().size() != 1 ||
        rows.get<0>()[0] != 7 || rows.get<1>()[0] != 8 || rows.get<2>()[0] != 9)
        return false;

    rows.push_back({1, 2, 3});
    return rows.size() == 2 && rows.get<1>().size() == 2 && rows.get<2>().size() == 2 &&
           rows.get<0>()[1] == 1 && rows.get<1>()[1] == 2 && rows.get<2>()[1] == 3;
}

int main() {
    return check_rollback(0) && check_rollback(1) && check_rollback(2) ? 0 : 1;
}
