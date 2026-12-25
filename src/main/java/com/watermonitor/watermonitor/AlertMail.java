package com.watermonitor.watermonitor;

import jakarta.persistence.Entity;
import jakarta.persistence.Id;
import jakarta.persistence.Column;

@Entity
public class AlertMail {
    @Id public Long id;
    public String alertStatus;
    public String eventTime;
    @Column(length = 1200) public String detail;
    public long createdAt;
    public long nextAttemptAt;
    public long sentAt;
    public int attempts;
    public boolean finished;
    public AlertMail() {}
}
