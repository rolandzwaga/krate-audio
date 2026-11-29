<?xml version="1.0" encoding="UTF-8"?>
<!--
  innexus-zoom.xsl - the Innexus editor zoom dropdown (specs/ui-zoom/plan.md section 7.2; ruled by the user
  2026-11-29). Identity transform for everything else.

    Header (template "Editor", container origin "0, 0", size "800, 50"):
      1. the INNEXUS title and the "Harmonic Resynthesis" subtitle shrink from 200 to 170 px wide (their text is far
         shorter), so they end before the zoom control;
      2. a "Zoom" label (186, 2, 56 x 10) and the ZoomMenu dropdown (186, 14, 56 x 20) follow the subtitle, before the
         Source selector at x 250, styled like the editor's other dropdowns (Partials, Voices). No control-tag, no
         session-tag (the steps come from the code; zoom is no parameter).

  Apply:
    npx xslt3 -xsl:specs/ui-zoom/xslt/innexus-zoom.xsl -s:plugins/innexus/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/innexus/editor.uidesc
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- 1. The two title labels. -->
  <xsl:template match="template[@name='Editor']/view[@origin='0, 0' and @size='800, 50']
                       /view[@class='CTextLabel' and (@title='INNEXUS' or @title='Harmonic Resynthesis')]/@size">
    <xsl:attribute name="size" select="concat('170, ', normalize-space(substring-after(., ',')))"/>
  </xsl:template>

  <!-- 2. The zoom label and dropdown, right after the subtitle. -->
  <xsl:template match="template[@name='Editor']/view[@origin='0, 0' and @size='800, 50']
                       /view[@class='CTextLabel' and @title='Harmonic Resynthesis']">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
    <xsl:text>&#10;&#10;      </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): after the title, before Source </xsl:comment>
    <xsl:text>&#10;      </xsl:text>
    <view class="CTextLabel" origin="186, 2" size="56, 10" text-alignment="center" font="value-font"
          font-color="text-secondary" back-color="~ TransparentCColor" title="Zoom"/>
    <xsl:text>&#10;      </xsl:text>
    <view custom-view-name="ZoomMenu" class="COptionMenu" origin="186, 14" size="56, 20" font="value-font"
          font-color="text-primary" back-color="bg-panel" frame-color="text-dim"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>
</xsl:stylesheet>
