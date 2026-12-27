import { useEffect, useRef, useState, useCallback } from "react";

interface VuMeterProps {
  isPlaying: boolean;
  channels?: number;
  width?: number;
  height?: number;
}

export default function VuMeter({
  isPlaying,
  channels = 2,
  width = 300,
  height = 120,
}: VuMeterProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const animationRef = useRef<number>(0);
  const levelsRef = useRef<number[]>(Array(channels).fill(0));
  const peaksRef = useRef<number[]>(Array(channels).fill(0));
  const peakHoldRef = useRef<number[]>(Array(channels).fill(0));
  const targetLevelsRef = useRef<number[]>(Array(channels).fill(0));
  const lastTargetChangeRef = useRef<number>(Date.now());

  const drawVuMeter = useCallback(
    (ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, level: number, peak: number) => {
      const meterWidth = w;
      const meterHeight = h;

      // Background
      ctx.fillStyle = "#1a1a1a";
      ctx.fillRect(x, y, meterWidth, meterHeight);

      // Border
      ctx.strokeStyle = "#333";
      ctx.lineWidth = 1;
      ctx.strokeRect(x, y, meterWidth, meterHeight);

      // Inner shadow
      const gradient = ctx.createLinearGradient(x, y, x, y + meterHeight);
      gradient.addColorStop(0, "rgba(0,0,0,0.3)");
      gradient.addColorStop(1, "rgba(0,0,0,0)");
      ctx.fillStyle = gradient;
      ctx.fillRect(x + 1, y + 1, meterWidth - 2, meterHeight - 2);

      // Scale markings
      const segments = 20;
      const segmentWidth = (meterWidth - 8) / segments;
      const barHeight = meterHeight - 16;
      const barY = y + 8;

      for (let i = 0; i < segments; i++) {
        const segX = x + 4 + i * segmentWidth;
        const normalizedPos = i / segments;

        let color: string;
        if (normalizedPos < 0.6) {
          // Green zone
          const greenIntensity = Math.floor(180 + normalizedPos * 100);
          color = `rgb(0, ${greenIntensity}, 0)`;
        } else if (normalizedPos < 0.8) {
          // Yellow zone
          color = `rgb(${Math.floor((normalizedPos - 0.6) * 1275)}, ${Math.floor(255 - (normalizedPos - 0.6) * 500)}, 0)`;
        } else {
          // Red zone
          color = `rgb(255, ${Math.floor(80 - (normalizedPos - 0.8) * 400)}, 0)`;
        }

        // Dim background segment
        ctx.fillStyle = "rgba(50, 50, 50, 0.5)";
        ctx.fillRect(segX + 1, barY, segmentWidth - 2, barHeight);

        // Lit segment
        const litLevel = level * segments;
        if (i < litLevel) {
          const brightness = Math.min(1, (litLevel - i));
          ctx.globalAlpha = brightness;
          ctx.fillStyle = color;
          ctx.fillRect(segX + 1, barY, segmentWidth - 2, barHeight);

          // Glow effect
          ctx.shadowColor = color;
          ctx.shadowBlur = 4;
          ctx.fillRect(segX + 1, barY, segmentWidth - 2, barHeight);
          ctx.shadowBlur = 0;
          ctx.globalAlpha = 1;
        }
      }

      // Peak indicator
      const peakX = x + 4 + peak * (meterWidth - 8);
      ctx.fillStyle = "#ff4444";
      ctx.shadowColor = "#ff4444";
      ctx.shadowBlur = 6;
      ctx.fillRect(peakX - 1, barY - 2, 3, barHeight + 4);
      ctx.shadowBlur = 0;

      // dB scale labels
      ctx.fillStyle = "#666";
      ctx.font = "9px monospace";
      ctx.textAlign = "center";
      const dbLabels = ["-∞", "-40", "-30", "-20", "-12", "-6", "-3", "0", "+3"];
      for (let i = 0; i < dbLabels.length; i++) {
        const labelX = x + 4 + (i / (dbLabels.length - 1)) * (meterWidth - 8);
        ctx.fillText(dbLabels[i], labelX, y + meterHeight - 1);
      }
    },
    []
  );

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;

    const ctx = canvas.getContext("2d");
    if (!ctx) return;

    const animate = () => {
      const now = Date.now();
      const timeSinceLastChange = now - lastTargetChangeRef.current;

      // Generate new target levels periodically when playing
      if (isPlaying && timeSinceLastChange > 50 + Math.random() * 100) {
        for (let ch = 0; ch < channels; ch++) {
          // Simulate music-like level changes
          const baseLevel = 0.4 + Math.random() * 0.4;
          const variation = Math.sin(now * 0.003 + ch * 2) * 0.15;
          const pulse = Math.random() > 0.9 ? 0.2 : 0;
          targetLevelsRef.current[ch] = Math.max(0.05, Math.min(0.95, baseLevel + variation + pulse));
        }
        lastTargetChangeRef.current = now;
      } else if (!isPlaying) {
        for (let ch = 0; ch < channels; ch++) {
          targetLevelsRef.current[ch] = 0;
        }
      }

      // Smooth interpolation
      for (let ch = 0; ch < channels; ch++) {
        const target = targetLevelsRef.current[ch];
        const current = levelsRef.current[ch];
        const attackRate = 0.3; // Fast attack
        const releaseRate = 0.05; // Slow release

        if (target > current) {
          levelsRef.current[ch] = current + (target - current) * attackRate;
        } else {
          levelsRef.current[ch] = current + (target - current) * releaseRate;
        }

        // Peak hold
        if (levelsRef.current[ch] > peaksRef.current[ch]) {
          peaksRef.current[ch] = levelsRef.current[ch];
          peakHoldRef.current[ch] = now;
        } else if (now - peakHoldRef.current[ch] > 1500) {
          // Peak decay after hold time
          peaksRef.current[ch] = Math.max(0, peaksRef.current[ch] - 0.01);
        }
      }

      // Clear canvas
      ctx.clearRect(0, 0, width, height);

      // Draw background
      ctx.fillStyle = "#0d0d0d";
      ctx.fillRect(0, 0, width, height);

      // Draw each channel's VU meter
      const channelHeight = (height - 10) / channels;
      for (let ch = 0; ch < channels; ch++) {
        const meterY = 5 + ch * channelHeight;
        drawVuMeter(
          ctx,
          5,
          meterY,
          width - 10,
          channelHeight - 5,
          levelsRef.current[ch],
          peaksRef.current[ch]
        );

        // Channel label
        ctx.fillStyle = "#888";
        ctx.font = "bold 10px monospace";
        ctx.textAlign = "left";
        ctx.fillText(ch === 0 ? "L" : "R", width - 18, meterY + channelHeight / 2 + 3);
      }

      animationRef.current = requestAnimationFrame(animate);
    };

    animate();

    return () => {
      cancelAnimationFrame(animationRef.current);
    };
  }, [isPlaying, channels, width, height, drawVuMeter]);

  return (
    <div className="vu-meter-container">
      <canvas
        ref={canvasRef}
        width={width}
        height={height}
        className="rounded-lg"
        style={{ imageRendering: "pixelated" }}
      />
    </div>
  );
}
