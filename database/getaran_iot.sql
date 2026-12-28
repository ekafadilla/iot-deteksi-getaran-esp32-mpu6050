-- ============================================================================
-- SKEMA DATABASE MYSQL / PHPMYADMIN
-- Sistem Deteksi Getaran Tanah Berbasis IoT (ESP32, MPU6050, OLED & Website)
-- ============================================================================
-- Cara import di phpMyAdmin:
--   1. Buka http://localhost/phpmyadmin
--   2. Klik tab "Import"
--   3. Pilih file database/getaran_iot.sql ini lalu klik "Go" / "Import"
-- ============================================================================

CREATE DATABASE IF NOT EXISTS `getaran_iot`
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE `getaran_iot`;

-- 1. Tabel riwayat pembacaan sensor
CREATE TABLE IF NOT EXISTS `sensor_readings` (
  `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
  `created_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `rms` DOUBLE NOT NULL,
  `peak` DOUBLE NOT NULL,
  `ax` DOUBLE NOT NULL,
  `ay` DOUBLE NOT NULL,
  `az` DOUBLE NOT NULL,
  `resultant` DOUBLE NOT NULL,
  `status` VARCHAR(16) NOT NULL,
  `source` VARCHAR(32) NOT NULL DEFAULT 'ESP32',
  PRIMARY KEY (`id`),
  INDEX `idx_created_at` (`created_at`),
  INDEX `idx_status` (`status`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- 2. Tabel log permanen kejadian peringatan (WASPADA / BAHAYA)
CREATE TABLE IF NOT EXISTS `alert_events` (
  `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
  `created_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `status` VARCHAR(16) NOT NULL,
  `rms` DOUBLE NOT NULL,
  `peak` DOUBLE NOT NULL,
  `warn_threshold` DOUBLE NOT NULL,
  `danger_threshold` DOUBLE NOT NULL,
  `note` VARCHAR(255) DEFAULT NULL,
  PRIMARY KEY (`id`),
  INDEX `idx_alert_created_at` (`created_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- 3. Tabel konfigurasi batas threshold sistem
CREATE TABLE IF NOT EXISTS `system_config` (
  `config_key` VARCHAR(64) NOT NULL,
  `config_value` VARCHAR(128) NOT NULL,
  `updated_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  PRIMARY KEY (`config_key`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- 4. Tabel status live perangkat ESP32 (1 baris aktif, id = 1)
CREATE TABLE IF NOT EXISTS `device_state` (
  `id` TINYINT UNSIGNED NOT NULL,
  `last_ingest_at` DATETIME DEFAULT NULL,
  `rms` DOUBLE NOT NULL DEFAULT 0,
  `peak` DOUBLE NOT NULL DEFAULT 0,
  `ax` DOUBLE NOT NULL DEFAULT 0,
  `ay` DOUBLE NOT NULL DEFAULT 0,
  `az` DOUBLE NOT NULL DEFAULT 1,
  `resultant` DOUBLE NOT NULL DEFAULT 1,
  `baseline_g` DOUBLE NOT NULL DEFAULT 1,
  `status` VARCHAR(16) NOT NULL DEFAULT 'AMAN',
  `last_danger_at` DATETIME DEFAULT NULL,
  `last_alert_logged_status` VARCHAR(16) NOT NULL DEFAULT 'AMAN',
  `last_alert_logged_at` DATETIME DEFAULT NULL,
  `rssi` INT NOT NULL DEFAULT 0,
  `device_ip` VARCHAR(45) NOT NULL DEFAULT '',
  `tick_counter` INT UNSIGNED NOT NULL DEFAULT 0,
  `started_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Data default threshold
INSERT IGNORE INTO `system_config` (`config_key`, `config_value`) VALUES
  ('warn_threshold', '0.050'),
  ('danger_threshold', '0.150');

-- Baris awal status perangkat
INSERT IGNORE INTO `device_state` (`id`) VALUES (1);
