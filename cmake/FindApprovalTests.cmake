find_path(APPROVAL_TESTS_INCLUDE ApprovalTests.hpp REQUIRED)
add_library(ApprovalTests::ApprovalTests INTERFACE IMPORTED)
target_include_directories(ApprovalTests::ApprovalTests INTERFACE ${APPROVAL_TESTS_INCLUDE})
