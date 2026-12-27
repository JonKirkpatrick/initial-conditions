#pragma once

/**
 * @file Astro.hpp
 * @brief Astronomical mechanics, celestial positioning, and temporal tracking system.
 * 
 * Provides analytical routines for calculating solar and lunar positions using 
 * truncated Meeus series, eclipses, sidereal time (GMST/LST), starfield rotation
 * matrices, and day/night light coloration curves.
 */

#include <SFML/Graphics/Glsl.hpp>
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace Astro {

    /**
     * @brief Astronomical time metrics.
     */
    struct Time
    {
        double julianDate;      ///< Full Julian Date (JDN + time fraction).
        double julianCenturies; ///< Julian centuries elapsed since epoch J2000.0.
        double gmst;            ///< Greenwich Mean Sidereal Time in degrees [0, 360).
        double lst;             ///< Local Sidereal Time in degrees [0, 360).
    };

    /**
     * @brief How the sun, moon and Earth's shadow overlap, for the observer.
     */
    struct Eclipse
    {
        float sunVisible;     ///< Share of the sun's disc that the moon leaves uncovered [0, 1].
        float daylight;       ///< How bright the day looks for it [0, 1]. Eyes adapt, so it falls slowly at first.
        float sunMoonNear;    ///< Rises from 0 to 1 as the moon closes in on the sun, before they touch.
        float sunRadius;      ///< Radius of the sun's disc, in moon radii.
        glm::vec3 earthShadow;///< From the moon to the middle of Earth's shadow, in moon radii.
        float umbraRadius;    ///< Radius of the full shadow at the moon, in moon radii.
        float penumbraRadius; ///< Radius of the partial shadow around it, in moon radii.
    };

    /**
     * @brief Complete snapshot of celestial environment state for rendering.
     */
    struct State
    {
        Time astroTime;                  ///< Astronomical time parameters.
        sf::Glsl::Vec3 sunDirection;     ///< Normalized unit vector pointing to the sun in world coordinates.
        sf::Glsl::Vec4 sunColor;         ///< Direct sunlight RGB color + intensity factor (W).
        sf::Glsl::Vec3 moonDirection;    ///< Normalized unit vector pointing to where the moon is drawn (see drawnMoonDirection).
        glm::vec3 moonNorth;             ///< Unit vector towards the north of the sky, which is the top of the moon's image.
        Eclipse eclipse;                 ///< How the sun, moon and Earth's shadow overlap.
        float epochOffset;               ///< Calibrated epoch angle in radians for starfield alignment.
        float starRotationMatrix[9];     ///< 3x3 row-major transformation matrix for orientation of background star sphere.
    };

    /**
     * @brief Intermediate container returning calculated sidereal time and epoch calibration.
     */
    struct TimeCalculationResult {
        Time astroTime;     ///< Populated astronomical time structure.
        float epochOffset;  ///< Calibrated starfield alignment offset in radians.
    };

    /** @brief Mathematical constant $\pi$. */
    constexpr double PI = 3.14159265358979323846;

    /**
     * @brief Converts angular degrees to radians.
     * @param degrees Angle in degrees.
     * @return Angle in radians.
     */
    inline double toRad(double degrees) 
    {
        return degrees * PI / 180.0;
    }

    /**
     * @brief Converts angular radians to degrees.
     * @param radians Angle in radians.
     * @return Angle in degrees.
     */
    inline double toDeg(double radians) 
    {
        return radians * 180.0 / PI;
    }

    /**
     * @brief Calculates astronomical time variables (Julian Date, GMST, LST) based on observer location and time.
     * 
     * @param year Full calendar year (e.g. 2026).
     * @param month Month (1–12).
     * @param dayOfMonth Day of month (1–31).
     * @param localTime Fractional solar hour of day [0.0, 24.0).
     * @param longitude Observer geographic longitude in degrees (East positive, West negative).
     * @return Calculated `TimeCalculationResult` struct containing `Time` metrics and `epochOffset`.
     */
    inline TimeCalculationResult computeSiderealTime(int year, int month, int dayOfMonth, float localTime, float longitude)
    {
        double a   = std::floor((14.0 - month) / 12.0);
        double y   = year + 4800.0 - a;
        double m   = month + 12.0 * a - 3.0;
        double jdn = dayOfMonth
                   + std::floor((153.0 * m + 2.0) / 5.0)
                   + 365.0 * y
                   + std::floor(y / 4.0)
                   - std::floor(y / 100.0)
                   + std::floor(y / 400.0)
                   - 32045.0;

        // Convert local time to UTC based on pure longitude
        double utcTime      = static_cast<double>(localTime) - (static_cast<double>(longitude) / 15.0);
        double dayFraction  = (utcTime / 24.0) - 0.5;
        double daysSinceJ2000 = (jdn - 2451545.0) + dayFraction;

        Time t;
        t.julianDate      = jdn + dayFraction;
        t.julianCenturies = daysSinceJ2000 / 36525.0;

        // Calculate GMST
        t.gmst = std::fmod(280.46061837 + 360.98564736629 * daysSinceJ2000, 360.0);
        if (t.gmst < 0.0) {
            t.gmst += 360.0;
        }

        // Calculate LST
        t.lst = std::fmod(t.gmst + static_cast<double>(longitude), 360.0);
        if (t.lst < 0.0) {
            t.lst += 360.0;
        }

        // Apply texture calibration offset (-110 degrees) to the epoch offset
        constexpr double TEXTURE_CALIBRATION_DEGREES = -110.0;
        double calibratedLST = std::fmod(t.lst + TEXTURE_CALIBRATION_DEGREES, 360.0);
        if (calibratedLST < 0.0) {
            calibratedLST += 360.0;
        }

        float epochOffset = static_cast<float>(toRad(calibratedLST));

        return { t, epochOffset };
    }

    /**
     * @brief Computes a 3x3 rotation matrix for transforming background skybox star coordinates.
     * 
     * @param latitude Observer latitude in degrees.
     * @param longitude Observer longitude in degrees.
     * @param epochOffset Starfield texture alignment angle in radians.
     * @param[out] outMatrix Array of 9 floats receiving the 3x3 row-major transformation matrix.
     */
    inline void computeStarRotationMatrix(float latitude, float longitude, float epochOffset, float outMatrix[9])
    {
        float lat = (90.0f - latitude) * static_cast<float>(PI) / 180.0f;
        float lon = longitude * static_cast<float>(PI) / 180.0f;
        lon -= epochOffset;

        outMatrix[0] = -std::cos(lon);
        outMatrix[1] = 0.0f;
        outMatrix[2] = -std::sin(lon);

        outMatrix[3] = std::sin(lon) * std::sin(lat);
        outMatrix[4] = std::cos(lat);
        outMatrix[5] = -std::cos(lon) * std::sin(lat);

        outMatrix[6] = std::sin(lon) * std::cos(lat);
        outMatrix[7] = -std::sin(lat);
        outMatrix[8] = -std::cos(lon) * std::cos(lat);
    }

    /** @brief Where a body is, as seen from the middle of the Earth. */
    struct EclipticPosition
    {
        double longitude; ///< Degrees along the ecliptic.
        double latitude;  ///< Degrees north of the ecliptic.
        double distance;  ///< Kilometres.
    };

    /**
     * @brief Computes the position of the Sun to about 0.01 degrees (Meeus, *Astronomical Algorithms*, Ch. 25).
     * @param T Julian centuries since J2000.0.
     */
    inline EclipticPosition computeSunPosition(double T)
    {
        const double meanLongitude = 280.46646 + 36000.76983 * T;
        const double M             = toRad(357.52911 + 35999.05029 * T); // Mean anomaly
        const double eccentricity  = 0.016708634 - 0.000042037 * T;

        const double centre = (1.914602 - 0.004817 * T) * std::sin(M)
                            + 0.019993 * std::sin(2.0 * M)
                            + 0.000289 * std::sin(3.0 * M);

        constexpr double KM_PER_AU  = 149597870.7;
        constexpr double ABERRATION = 0.00569; // Degrees the Sun moves while its light travels here
        const double distance = 1.000001018 * (1.0 - eccentricity * eccentricity)
                              / (1.0 + eccentricity * std::cos(M + toRad(centre)));

        return { meanLongitude + centre - ABERRATION, 0.0, distance * KM_PER_AU };
    }

    /**
     * @brief Computes the position of the Moon to about 0.005 degrees, with the largest terms of Meeus Ch. 47.
     * @param T Julian centuries since J2000.0.
     */
    inline EclipticPosition computeMoonPosition(double T)
    {
        const double meanLongitude = 218.3164477 + 481267.88123421 * T;
        const double L  = toRad(meanLongitude);
        const double D  = toRad(297.8501921 + 445267.1114034 * T); // Mean angle from the Sun
        const double Ms = toRad(357.5291092 +  35999.0502909 * T); // Sun's mean anomaly
        const double M  = toRad(134.9633964 + 477198.8675055 * T); // Moon's mean anomaly
        const double F  = toRad( 93.2720950 + 483202.0175233 * T); // Moon's argument of latitude

        // How many times each angle above goes into a term, then its size in degrees and kilometres
        struct Term { int d, ms, m, f; double angle, distance; };
        static constexpr Term LONGITUDE_TERMS[] = {
            {  0,  0,  1,  0,  6.288774, -20905.355 }, {  2,  0, -1,  0,  1.274027,  -3699.111 },
            {  2,  0,  0,  0,  0.658314,  -2955.968 }, {  0,  0,  2,  0,  0.213618,   -569.925 },
            {  0,  1,  0,  0, -0.185116,     48.888 }, {  0,  0,  0,  2, -0.114332,     -3.149 },
            {  2,  0, -2,  0,  0.058793,    246.158 }, {  2, -1, -1,  0,  0.057066,   -152.138 },
            {  2,  0,  1,  0,  0.053322,   -170.733 }, {  2, -1,  0,  0,  0.045758,   -204.586 },
            {  0,  1, -1,  0, -0.040923,   -129.620 }, {  1,  0,  0,  0, -0.034720,    108.743 },
            {  0,  1,  1,  0, -0.030383,    104.755 }, {  2,  0,  0, -2,  0.015327,     10.321 },
            {  0,  0,  1,  2, -0.012528,      0.000 }, {  0,  0,  1, -2,  0.010980,     79.661 },
            {  4,  0, -1,  0,  0.010675,    -34.782 }, {  0,  0,  3,  0,  0.010034,    -23.210 },
            {  4,  0, -2,  0,  0.008548,    -21.636 }, {  2,  1, -1,  0, -0.007888,     24.208 },
            {  2,  1,  0,  0, -0.006766,     30.824 }, {  1,  0, -1,  0, -0.005163,     -8.379 },
            {  1,  1,  0,  0,  0.004987,    -16.675 }, {  2, -1,  1,  0,  0.004036,    -12.831 },
            {  2,  0,  2,  0,  0.003994,    -10.445 }, {  4,  0,  0,  0,  0.003861,    -11.650 },
            {  2,  0, -3,  0,  0.003665,     14.403 }, {  0,  1, -2,  0, -0.002689,     -7.003 },
            {  2,  0, -1,  2, -0.002602,      0.000 }, {  2, -1, -2,  0,  0.002390,     10.056 },
            {  1,  0,  1,  0, -0.002348,      6.322 }, {  2, -2,  0,  0,  0.002236,     -9.884 },
        };
        static constexpr Term LATITUDE_TERMS[] = {
            {  0,  0,  0,  1,  5.128122 }, {  0,  0,  1,  1,  0.280602 }, {  0,  0,  1, -1,  0.277693 },
            {  2,  0,  0, -1,  0.173237 }, {  2,  0, -1,  1,  0.055413 }, {  2,  0, -1, -1,  0.046271 },
            {  2,  0,  0,  1,  0.032573 }, {  0,  0,  2,  1,  0.017198 }, {  2,  0,  1, -1,  0.009266 },
            {  0,  0,  2, -1,  0.008822 }, {  2, -1,  0, -1,  0.008216 }, {  2,  0, -2, -1,  0.004324 },
            {  2,  0,  1,  1,  0.004200 }, {  2,  1,  0, -1, -0.003359 }, {  2, -1, -1,  1,  0.002463 },
            {  2, -1,  0,  1,  0.002211 }, {  2, -1, -1, -1,  0.002065 }, {  0,  1, -1, -1, -0.001870 },
            {  4,  0, -1, -1,  0.001828 }, {  0,  1,  0,  1, -0.001794 }, {  0,  0,  0,  3, -0.001749 },
            {  0,  1, -1,  1, -0.001565 }, {  1,  0,  0,  1, -0.001491 }, {  0,  1,  1,  1, -0.001475 },
            {  0,  1,  1, -1, -0.001410 }, {  0,  1,  0, -1, -0.001344 }, {  1,  0,  0, -1, -0.001335 },
        };

        const auto angleOf = [&](const Term& term) { return term.d * D + term.ms * Ms + term.m * M + term.f * F; };

        // Terms that involve the Sun's anomaly weaken as the Earth's orbit gets rounder
        const double roundness = 1.0 - 0.002516 * T;
        const auto weight = [&](const Term& term) { return std::pow(roundness, std::abs(term.ms)); };

        // The pull of Venus and the Earth's flattening come first
        const double venus = toRad(119.75 + 131.849 * T);
        double longitude   = 0.003958 * std::sin(venus) + 0.001962 * std::sin(L - F);
        double latitude    = -0.002235 * std::sin(L);
        double distance    = 385000.56;
        for (const Term& term : LONGITUDE_TERMS)
        {
            longitude += term.angle * weight(term) * std::sin(angleOf(term));
            distance  += term.distance * weight(term) * std::cos(angleOf(term));
        }
        for (const Term& term : LATITUDE_TERMS)
            latitude += term.angle * weight(term) * std::sin(angleOf(term));

        return { meanLongitude + longitude, latitude, distance };
    }

    /**
     * @brief Turns ecliptic coordinates into a unit vector in the world: X east, Y up, Z south.
     * @param longitude Ecliptic longitude in degrees.
     * @param latitude Ecliptic latitude in degrees.
     * @param time When it is seen.
     * @param observerLatitude Geographic latitude in degrees.
     */
    inline glm::dvec3 eclipticToWorld(double longitude, double latitude, const Time& time, double observerLatitude)
    {
        const double lon  = toRad(longitude);
        const double lat  = toRad(latitude);
        const double tilt = toRad(23.439291111 - 0.013004167 * time.julianCenturies);

        // Equatorial: X towards the spring equinox, Z towards the celestial north pole
        const double x = std::cos(lat) * std::cos(lon);
        const double y = std::cos(lat) * std::sin(lon) * std::cos(tilt) - std::sin(lat) * std::sin(tilt);
        const double z = std::cos(lat) * std::sin(lon) * std::sin(tilt) + std::sin(lat) * std::cos(tilt);

        // Turn with the Earth, so that X is where the celestial equator crosses due south
        const double turn = toRad(time.lst);
        const double overhead =  x * std::cos(turn) + y * std::sin(turn);
        const double east     = -x * std::sin(turn) + y * std::cos(turn);

        const double observer = toRad(observerLatitude);
        return { east,
                 z * std::sin(observer) + overhead * std::cos(observer),
                 overhead * std::sin(observer) - z * std::cos(observer) };
    }

    /** @brief Angle between two unit vectors in radians, exact even when it is tiny. */
    inline double angleBetween(const glm::dvec3& a, const glm::dvec3& b)
    {
        return std::atan2(glm::length(glm::cross(a, b)), glm::dot(a, b));
    }

    /**
     * @brief Share of the sun's disc that the moon leaves uncovered.
     * @param sun Radius of the sun.
     * @param moon Radius of the moon.
     * @param apart Distance between their middles, in the same unit.
     */
    inline double uncoveredShare(double sun, double moon, double apart)
    {
        if (apart >= sun + moon)            return 1.0;
        if (apart <= std::abs(sun - moon))  return moon >= sun ? 0.0 : 1.0 - (moon * moon) / (sun * sun);

        // Area of the lens where two circles overlap
        const double sunAngle  = std::acos(std::clamp((apart * apart + sun * sun - moon * moon) / (2.0 * apart * sun), -1.0, 1.0));
        const double moonAngle = std::acos(std::clamp((apart * apart + moon * moon - sun * sun) / (2.0 * apart * moon), -1.0, 1.0));
        const double lens = sun  * sun  * (sunAngle  - 0.5 * std::sin(2.0 * sunAngle))
                          + moon * moon * (moonAngle - 0.5 * std::sin(2.0 * moonAngle));
        return 1.0 - lens / (PI * sun * sun);
    }

    /// Radius the moon is drawn with, about nine times its real one. Must match celestial.glsl.
    constexpr double DRAWN_MOON_RADIUS = 2.5 * PI / 180.0;

    /**
     * @brief Where to draw the moon.
     *
     * As it is drawn larger than life, it would cover the sun for most of a day, and wherever the
     * observer stood. Near the sun, the gap between them is therefore enlarged just as much, so that
     * eclipses look right, start and end on time, and are total only where they should be.
     *
     * @param sun Unit vector towards the sun.
     * @param moon Unit vector towards the moon.
     * @param sunRadius Real angular radius of the sun in radians.
     * @param moonRadius Real angular radius of the moon in radians.
     */
    inline glm::dvec3 drawnMoonDirection(const glm::dvec3& sun, const glm::dvec3& moon, double sunRadius, double moonRadius)
    {
        const double fullUntil = (sunRadius + moonRadius) * 1.1; // Just before they touch
        const double noneFrom  = toRad(25.0);
        const double apart     = angleBetween(sun, moon);
        if (apart >= noneFrom || apart < 1e-9) return moon;

        const double t     = std::clamp((apart - fullUntil) / (noneFrom - fullUntil), 0.0, 1.0);
        const double share = 1.0 - t * t * (3.0 - 2.0 * t);
        const double extra = (DRAWN_MOON_RADIUS / moonRadius - 1.0) * std::min(apart, fullUntil) * share;

        const glm::dvec3 away = glm::normalize(moon - sun * glm::dot(sun, moon));
        return sun * std::cos(apart + extra) + away * std::sin(apart + extra);
    }

    /**
     * @brief Computes complete astronomical system environment state for given date/time and location.
     * 
     * Evaluates sun position/color temperature, sidereal time parameters, celestial star matrix, 
     * lunar position, and eclipses.
     * 
     * @param year Calendar year.
     * @param month Month (1–12).
     * @param dayOfMonth Day of month (1–31).
     * @param timeOfDay Time of day in decimal hours [0.0, 24.0), as mean solar time at the longitude.
     * @param latitude Observer latitude in degrees.
     * @param longitude Observer longitude in degrees.
     * @return Fully populated `State` structure for sky rendering and directional lighting.
     */
    inline State calculateState(int year, int month, int dayOfMonth, double timeOfDay, float latitude, float longitude)
    {
        State state;

        // 1. Sidereal Time calculations
        auto timeResult = computeSiderealTime(year, month, dayOfMonth, static_cast<float>(timeOfDay), longitude);
        state.astroTime   = timeResult.astroTime;
        state.epochOffset = timeResult.epochOffset;

        // 2. Sun and moon, first from the middle of the Earth and then from where the observer
        //    stands on it. That shifts the moon by up to a degree, twice its own width
        constexpr double EARTH_RADIUS = 6378.14, MOON_RADIUS = 1737.4, SUN_RADIUS = 696000.0; // Kilometres
        constexpr double CLOCK_DRIFT  = 69.0 / 86400.0 / 36525.0; // The Earth's rotation lags steady time by 69 s

        const double T = state.astroTime.julianCenturies + CLOCK_DRIFT;
        const EclipticPosition sun  = computeSunPosition(T);
        const EclipticPosition moon = computeMoonPosition(T);
        const glm::dvec3 sunFromEarth  = eclipticToWorld(sun.longitude, sun.latitude, state.astroTime, latitude);
        const glm::dvec3 moonFromEarth = eclipticToWorld(moon.longitude, moon.latitude, state.astroTime, latitude);

        // The Earth is a little flattened, so its middle is not quite straight down
        constexpr double FLATTENING = 1.0 / 298.257;
        const double lat        = toRad(latitude);
        const double slant      = FLATTENING * std::sin(2.0 * lat);
        const double fromMiddle = EARTH_RADIUS * (1.0 - FLATTENING * std::sin(lat) * std::sin(lat));
        const glm::dvec3 observer(0.0, fromMiddle * std::cos(slant), fromMiddle * std::sin(slant));

        const glm::dvec3 toSun  = sunFromEarth * sun.distance - observer;
        const glm::dvec3 toMoon = moonFromEarth * moon.distance - observer;
        const glm::dvec3 sunDirection  = glm::normalize(toSun);
        const glm::dvec3 moonDirection = glm::normalize(toMoon);
        const double sunRadius  = std::asin(SUN_RADIUS / glm::length(toSun));
        const double moonRadius = std::asin(MOON_RADIUS / glm::length(toMoon));

        const glm::dvec3 drawnMoon = drawnMoonDirection(sunDirection, moonDirection, sunRadius, moonRadius);
        state.sunDirection  = sf::Glsl::Vec3(sunDirection.x, sunDirection.y, sunDirection.z);
        state.moonDirection = sf::Glsl::Vec3(drawnMoon.x, drawnMoon.y, drawnMoon.z);
        state.moonNorth     = glm::vec3(eclipticToWorld(0.0, 90.0, state.astroTime, latitude));

        // 3. Eclipses. The moon passes through the Earth's shadow at the same moment for everyone,
        //    so that part is worked out from the middle of the Earth
        Eclipse& eclipse     = state.eclipse;
        const double visible = uncoveredShare(sunRadius, moonRadius, angleBetween(sunDirection, moonDirection));
        eclipse.sunVisible   = static_cast<float>(visible);
        eclipse.daylight     = static_cast<float>(0.14 + 0.86 * std::pow(visible, 0.4));
        eclipse.sunRadius    = static_cast<float>(sunRadius / moonRadius);

        const double gap     = toDeg(angleBetween(sunDirection, moonDirection));
        const double near    = std::clamp((3.0 - gap) / (3.0 - 0.8), 0.0, 1.0);
        eclipse.sunMoonNear  = static_cast<float>(near * near * (3.0 - 2.0 * near));

        const double moonParallax = std::asin(EARTH_RADIUS / moon.distance);
        const double sunParallax  = std::asin(EARTH_RADIUS / sun.distance);
        const double sunSize      = std::asin(SUN_RADIUS / sun.distance);
        const double moonSize     = std::asin(MOON_RADIUS / moon.distance);
        constexpr double AIR      = 1.02; // The atmosphere makes the shadow a little larger
        eclipse.umbraRadius    = static_cast<float>(AIR * (moonParallax + sunParallax - sunSize) / moonSize);
        eclipse.penumbraRadius = static_cast<float>(AIR * (moonParallax + sunParallax + sunSize) / moonSize);
        eclipse.earthShadow    = glm::vec3((-sunFromEarth - moonFromEarth) / moonSize);

        // Sun Color & Warming curve
        float elevationDeg    = static_cast<float>(toDeg(std::asin(sunDirection.y)));
        float sunHeightFactor = std::clamp((elevationDeg + 12.0f) / 90.0f, 0.0f, 1.0f);
        float warmth          = 1.0f - sunHeightFactor * 0.75f;

        state.sunColor = sf::Glsl::Vec4(
            1.00f,
            0.90f + warmth * 0.10f,
            0.65f + warmth * 0.30f,
            sunHeightFactor * 1.25f + 0.25f
        );

        // 4. Starfield Background Orientation matrix
        computeStarRotationMatrix(latitude, longitude, state.epochOffset, state.starRotationMatrix);

        return state;
    }

    /** @brief Number of days in a month (1–12) of a year. */
    inline int daysInMonth(int month, int year)
    {
        static constexpr int days[] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        const bool leapYear = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return days[month] + ((leapYear && month == 2) ? 1 : 0);
    }

    /**
     * @brief Advances in-game calendar and clock state based on delta time.
     * 
     * Handles progression of fractional hours, month length variations, leap years, 
     * and year rollovers.
     * 
     * @param dt Frame delta time in seconds.
     * @param realSecondsPerHour Time scale ratio (real seconds representing one in-game hour).
     * @param[in,out] gameTime In-game clock in hours [0.0, 24.0).
     * @param[in,out] day Day of month (1–31).
     * @param[in,out] month Month (1–12).
     * @param[in,out] year Full calendar year.
     */
    inline void advanceCalendar(double dt, double realSecondsPerHour, 
                                double& gameTime, int& day, int& month, int& year) 
    {
        gameTime += dt * (1.0 / realSecondsPerHour);
        if (gameTime >= 24.0) {
            gameTime -= 24.0;
            day++;
            
            if (day > daysInMonth(month, year)) {
                day = 1;
                month++;
                if (month > 12) {
                    month = 1;
                    year++;
                }
            }
        }
    }
} // namespace Astro