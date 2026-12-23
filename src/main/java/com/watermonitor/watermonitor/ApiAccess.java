package com.watermonitor.watermonitor;

import jakarta.servlet.http.HttpServletRequest;
import jakarta.servlet.http.HttpServletResponse;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.context.annotation.Configuration;
import org.springframework.web.servlet.HandlerInterceptor;
import org.springframework.web.servlet.config.annotation.InterceptorRegistry;
import org.springframework.web.servlet.config.annotation.WebMvcConfigurer;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;

@Configuration
public class ApiAccess implements WebMvcConfigurer, HandlerInterceptor {
    private final String deviceKey;
    private final String adminKey;

    public ApiAccess(@Value("${water.device-key}") String deviceKey,
                     @Value("${water.admin-key}") String adminKey) {
        if (deviceKey.length() < 32 || adminKey.length() < 32 || deviceKey.equals(adminKey)) {
            throw new IllegalArgumentException("WATER_DEVICE_KEY and WATER_ADMIN_KEY must be distinct, at least 32 characters");
        }
        this.deviceKey = deviceKey;
        this.adminKey = adminKey;
    }

    @Override
    public void addInterceptors(InterceptorRegistry registry) {
        registry.addInterceptor(this).addPathPatterns("/api/**");
    }

    private boolean matches(String expected, String actual) {
        return actual != null && MessageDigest.isEqual(expected.getBytes(StandardCharsets.UTF_8), actual.getBytes(StandardCharsets.UTF_8));
    }

    @Override
    public boolean preHandle(HttpServletRequest request, HttpServletResponse response, Object handler) throws Exception {
        response.setHeader("Cache-Control", "no-store");
        String path = request.getRequestURI();
        boolean read = "GET".equals(request.getMethod());
        boolean allowed = (read && (path.equals("/api/status") || path.equals("/api/history") || path.equals("/api/health")))
                || (path.equals("/api/status") && "POST".equals(request.getMethod()) && matches(deviceKey, request.getHeader("X-Device-Key")))
                || (path.equals("/api/control") && matches(adminKey, request.getHeader("X-Admin-Key")))
                || (path.equals("/api/control") && read && matches(deviceKey, request.getHeader("X-Device-Key")));
        if (!allowed) {
            response.setStatus(401);
            response.setContentType("application/json");
            response.getWriter().write("{\"error\":\"Unauthorized\"}");
        }
        return allowed;
    }
}
