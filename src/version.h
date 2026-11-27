/**
 * @file version.h
 * @brief Version information and build metadata for the gt project.
 *
 * This header defines compile-time constants for the project version,
 * release stage, application name, and compilation timestamp.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_VERSION_H
#define GT_VERSION_H

/**
 * @def GT_PROJECT_NAME
 * @brief Short name of the application executable.
 */
#define GT_PROJECT_NAME     "gt"

/**
 * @def GT_PROJECT_DESC
 * @brief One-line descriptive title of the project.
 */
#define GT_PROJECT_DESC     "GPG Text User Interface"

/**
 * @def GT_VERSION_MAJOR
 * @brief Major version number. Bumped on breaking changes or major redesigns.
 */
#define GT_VERSION_MAJOR    0

/**
 * @def GT_VERSION_MINOR
 * @brief Minor version number. Bumped when new functionality is added backward-compatibly.
 */
#define GT_VERSION_MINOR    1

/**
 * @def GT_VERSION_PATCH
 * @brief Patch level number. Bumped for backward-compatible bug fixes and minor tweaks.
 */
#define GT_VERSION_PATCH    0

/**
 * @def GT_VERSION_TAG
 * @brief Release tag suffix indicating release stage (e.g., "unrel", "alpha", "beta", "rc1", "rel").
 */
#define GT_VERSION_TAG      "unrel"

/**
 * @def GT_VERSION_STRING
 * @brief Canonical formatted full version string combining major, minor, patch, and tag.
 */
#define GT_VERSION_STRING   "0.1.0 (unrel)"

/**
 * @def GT_BUILD_DATE
 * @brief Date string captured at compilation time.
 */
#define GT_BUILD_DATE       __DATE__

/**
 * @def GT_BUILD_TIME
 * @brief Time string captured at compilation time.
 */
#define GT_BUILD_TIME       __TIME__

#endif /* GT_VERSION_H */
