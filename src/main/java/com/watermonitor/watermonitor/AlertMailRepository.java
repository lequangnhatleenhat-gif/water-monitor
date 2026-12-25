package com.watermonitor.watermonitor;

import org.springframework.data.jpa.repository.JpaRepository;
import java.util.Optional;

public interface AlertMailRepository extends JpaRepository<AlertMail, Long> {
    long countByCreatedAtGreaterThanEqual(long since);
    Optional<AlertMail> findFirstByAlertStatusOrderByCreatedAtDesc(String status);
    Optional<AlertMail> findFirstByFinishedFalseAndNextAttemptAtLessThanEqualOrderByCreatedAtAsc(long now);
}
