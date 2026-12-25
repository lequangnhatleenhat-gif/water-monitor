package com.watermonitor.watermonitor;

import org.springframework.boot.SpringApplication;
import org.springframework.boot.autoconfigure.SpringBootApplication;
import org.springframework.scheduling.annotation.EnableScheduling;

@SpringBootApplication
@EnableScheduling
public class WaterMonitorApplication {

	public static void main(String[] args) {
		SpringApplication.run(WaterMonitorApplication.class, args);
	}

}
