package com.watermonitor.watermonitor;

import jakarta.persistence.Entity;
import jakarta.persistence.Id;

@Entity
public class ControlSettings {
    @Id
    public Long id = 1L;
    public String pumpMode = "AUTO";
    public double waterThreshold = 70;
    public double tiltThreshold = 5;
    public Boolean buzzerEnabled = true;
    public long revision = 0;
    public long manualUntilMillis = 0;
    public ControlSettings() {}
}
